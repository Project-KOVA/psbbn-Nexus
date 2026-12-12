"""Link the local menu script cache into the pinned dashboard."""
import re
import struct

from dashboard_sine_table import PHDR, SHDR
from dashboard_startup_payload import CONTROL_SHA, GP, ROOT, replace, run, sha, wsl_path

DASHBOARD = '75014d92db0dc8cb38759b32fd617cabb2aae0c0124ab815c896c7fb48086b7a'
CODE = 0xb29000
STATE = 0xbc0240


def build(original, control, output):
    if sha(original) != DASHBOARD or sha(control) != CONTROL_SHA:
        raise ValueError('Expected the verified Photo v01 dashboard and English control')
    if original[0x1ae774:0x1ae890] != control[0x1ae774:0x1ae890]:
        raise ValueError('Unexpected XML module loader')
    output.mkdir(parents=True, exist_ok=True)
    input_elf = output/'input-bn'
    input_elf.write_bytes(original)
    try:
        got = run('mipsel-linux-gnu-readelf','-WA',wsl_path(input_elf)).decode()
    finally:
        input_elf.unlink()
    imports = dict(nx_original_verify='__sce_dnas2_symbol60010',
                   nx_original_valid='IsValidAmx__6ScriptPC12__amx_headeri')
    for name in ('strcmp','strncmp','strlen','memcmp','memcpy','malloc','free',
                 'pthread_once','pthread_mutex_init','pthread_mutex_lock','pthread_mutex_unlock'):
        imports[name] = name
    asm = ['.set noreorder', '.text']
    for wrapper, symbol in imports.items():
        offsets = re.findall(r'^\s*[0-9a-f]+\s+(-?\d+)\(gp\).*\s' + re.escape(symbol) + '$', got, re.M)
        if len(offsets) != 1:
            raise ValueError('Expected one dashboard GOT entry for ' + symbol)
        asm.extend([f'.globl {wrapper}', wrapper+':', f'li $gp,{GP:#x}', f'lw $t9,{offsets[0]}($gp)',
                    'jr $t9','nop'])
    (output/'imports.S').write_text('\n'.join(asm)+'\n')
    flags = ['-Os','-march=r5900','-msingle-float','-mabi=32','-mno-abicalls','-fno-pic',
             '-fno-pie','-G0','-ffreestanding','-fno-builtin','-U_FORTIFY_SOURCE',
             '-fno-stack-protector','-Wall','-Wextra','-Werror']
    for src, obj in [(ROOT/'src/dashboard_script_cache.c','cache.o'),
                     (ROOT/'src/dashboard_script_cache.S','entry.o'), (output/'imports.S','imports.o')]:
        run('mipsel-linux-gnu-gcc', *flags, '-c', wsl_path(src), '-o', wsl_path(output/obj))
    ld = output/'cache.ld'
    ld.write_text(f'SECTIONS {{ .text {CODE:#x} : {{ *(.text.entry) *(.text*) *(.rodata*) }} '
                  f'.bss {STATE:#x} (NOLOAD) : {{ *(.bss* COMMON) state_end = .; }} '
                  '.data : { *(.data*) } ASSERT(SIZEOF(.data) == 0, "unexpected initialized state") '
                  '/DISCARD/ : { *(*) } }\n')
    elf = output/'cache.elf'
    run('mipsel-linux-gnu-ld','-EL','-T',wsl_path(ld),'-o',wsl_path(elf),
        *(wsl_path(output/o) for o in ('entry.o','cache.o','imports.o')))
    symbols = run('mipsel-linux-gnu-nm','-n',wsl_path(elf)).decode()
    end = int(re.search(r'^(\w+) B state_end$', symbols, re.M)[1],16)
    assert re.search(r'^00b29000 T nx_script_cache_entry$', symbols, re.M)
    binary = output/'cache.bin'
    run('mipsel-linux-gnu-objcopy','-j','.text','-O','binary',wsl_path(elf),wsl_path(binary))
    payload = binary.read_bytes()
    (output/'cache.asm').write_bytes(run('mipsel-linux-gnu-objdump','-d',wsl_path(elf)))
    data = bytearray(original)
    ph, sh = struct.unpack_from('<II',data,28)
    phsize, phnum, shsize, shnum = struct.unpack_from('<4H',data,42)
    assert (phsize,phnum,shsize) == (PHDR.size,11,SHDR.size)
    rx, rw = ph+6*phsize, ph+7*phsize
    assert PHDR.unpack_from(data,rx) == (1,0x6b0000,0xb00000,0xb00000,0x28de4,0x28de4,5,4096)
    assert PHDR.unpack_from(data,rw) == (1,0x6d9000,0xb40000,0xb40000,0x3ec,0x80220,6,4096)
    cut = PHDR.unpack_from(data,rw)[1]
    growth = (len(payload)+4095) & ~4095
    assert CODE+growth < 0xb40000 and STATE <= end <= STATE+1024
    data[cut:cut] = payload.ljust(growth,b'\0')
    for i in range(phnum):
        entry = ph+i*phsize
        offset = PHDR.unpack_from(data,entry)[1]
        if offset >= cut:
            struct.pack_into('<I',data,entry+4,offset+growth)
    struct.pack_into('<II',data,rx+16,*([CODE+len(payload)-0xb00000]*2))
    struct.pack_into('<I',data,rw+20,end-0xb40000)
    struct.pack_into('<I',data,32,sh+growth)
    for i in range(shnum):
        entry = sh+growth+i*shsize
        offset = SHDR.unpack_from(data,entry)[4]
        if offset >= cut:
            struct.pack_into('<I',data,entry+16,offset+growth)
    # Replace just the call target. The original success/failure branches,
    # AMX version check, per-page registration and teardown remain in force.
    replace(data,0x5ae820,(0x8f99f92c,0x0320f809,0),(0,0x0c000000 | (CODE >> 2),0))
    return bytes(data), dict(dashboardSha256=sha(data), baselineDashboardSha256=DASHBOARD,
                             cacheCodeSha256=sha(payload), cacheCodeBytes=len(payload),
                             cacheStateBytes=end-STATE, maxCacheBytes=320*1024,
                             upstream='2730fdbc6a2b72f83338197b100ea6c65dee1a4b')
