"""Build the streamlined normal launcher against the compact v10 payloads."""
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

from build_card_scan import WORK, checked, digest, embedded, module, replace_once

BASE = WORK / 'compact-card-v07'
OUT = WORK / 'live-library-v11-4g'
OLD_ELF = '394e4b2f14592bf680a6392419a2e5c2b6c83dee07c615f2dd6c718e32480912'


def quiet_kernel(kernel):
    assert digest(kernel) == '573c6c358689c47106811087a78589152914a2314c6a93d859186202c1ddf78c'
    result = bytearray(kernel)
    # Pinned v05 System.map. Only the early debug renderer is suppressed.
    # A false return from trace_send ends each inlined setup/PROM trace row.
    entries = {0x8001e840:'d0ffbd27ff1f023c', 0x800c9490:'d0ffbd27ff1f023c',
               0x800cc7e0:'90ffbd276400bfaf', 0x800cd4e8:'a0ffbd2700000524'}
    for address, prefix in entries.items():
        offsets = []
        for i in range(struct.unpack_from('<H',kernel,44)[0]):
            kind,off,va,_,size,_,flags,_ = struct.unpack_from('<8I',kernel,52+32*i)
            if kind == 1 and flags & 1 and va <= address <= va+size-8:
                offsets.append(off+address-va)
        pos, = offsets
        assert result[pos:pos+8] == bytes.fromhex(prefix)
        result[pos:pos+8] = struct.pack('<2I',0x03e00008,0x00001025)
    return result


def build(ref, ps2dev, out=OUT, fast_crc=False):
    out.mkdir(parents=True,exist_ok=True)
    prior = checked(BASE/'NEXUS-MMCE.ELF',OLD_ELF)
    source = checked(BASE/'real_image.c','0f6f1f69d8c7b9542ad2359e016df8134f0f075d14ddb015233bdb21a206086c')
    source = replace_once(source,b'Nexus MMCE 4 GiB v07',b'Nexus MMCE 4 GiB v11')
    start = source.index(b'static int check_boot_file(')
    source = source[:start] + source[source.index(b'#ifndef PSBBN_FAST_BOOT',start):]
    source = replace_once(source,b'    scr_printf("%s", line);',b'    /* Keep boot diagnostics in NEXUS-BOOT.log. */')
    source = replace_once(source,b'init_scr(); _ps2sdk_init_timer();',
                          b'init_scr(); scr_printf("Loading Nexus MMCE..."); _ps2sdk_init_timer();')
    start = source.index(b'    scr_clear(); scr_setXY',source.index(b'    saved = save_report();'))
    end = source.index(b'#ifdef PSBBN_BOOT_BUILD\n#ifdef PSBBN_FAST_BOOT',start)
    source = source[:start]+source[end:]
    source = replace_once(source,b'    SleepThread();',b'    scr_printf("\\nBoot stopped. Check NEXUS-BOOT.log or run the diagnostic launcher.\\n");\n    SleepThread();')
    source = replace_once(source,b'                for (;;) storage_wait',b'                scr_printf("\\nCard journal recovery failed.");\n                for (;;) storage_wait')
    if fast_crc:
        # MIT implementation from the regular PSBBN-MMCE v13 launcher.
        crc = checked(ref/'include/crc32.h','7c0829f69f871ee9a2d51607a48e9dcbc0d56eca6b1fb0ad14905cff79eef659')
        (out/'crc32.h').write_bytes(crc)
        start = source.index(b'static unsigned int crc32(')
        end = source.index(b'\n}', start) + 2
        source = (source[:start] + b'#include "crc32.h"\n'
                  b'static unsigned int crc32(const unsigned char *p, unsigned int size)\n'
                  b'{ return ~psbbn_crc32_update(~0U, p, size); }' + source[end:])
        source = replace_once(source, b'Nexus MMCE 4 GiB v11', b'Nexus MMCE 4 GiB v15')
    (out/'real_image.c').write_bytes(source)
    header = checked(BASE/'boot_launch.h','324c9c635cdf6372fdadd0385981f10f5498be9e9aabfd80f5579908fa1f0ab1')
    header = header.replace(b'    scr_clear(); scr_setXY(0, 0);',b'')
    header = replace_once(header,b'int i, rv, pass = 1, interrupts, trace_ok;',b'int i, rv, pass = 1;')
    start = header.index(b'#ifdef PSBBN_EMULATOR_BUILD\n    scr_printf("Linux log')
    end = header.index(b'    report("H0 Closing',start)
    header = header[:start]+header[end:]
    # Preserve the exception screen and the error path if Linux returns.
    header = b'\n'.join(line for line in header.split(b'\n') if not line.lstrip().startswith(b'psbbn_trace("H'))
    (out/'boot_launch.h').write_bytes(header)
    sound = checked(BASE/'sound_start.h','61f7d492b47eacca9ad38cc7ecf9eb07372b66206af280a8de37e10f6045b50e')
    (out/'sound_start.h').write_bytes(replace_once(sound,b'        for (;;) storage_wait',
        b'        scr_printf("\\nSound driver timed out during %s.", phases[sound_start_work.phase]);\n        for (;;) storage_wait'))
    (out/'real_checks.h').write_bytes(checked(BASE/'real_checks.h','7b0851c14d49dc11da9d67c71c0fd77d33e9e410b5b00bcd7c8fed71c49c9982'))
    checked(BASE/'linkfile','02fdf315527b15de82ab50542af99c6b1df7ff2917e08cc6c81299a49f881d96')
    checked(BASE/'modules.o','a2c9b4a3f18fd73dc56e0829acceb08646ea2c9b241a3d0e38d185e7f706ddce')
    checked(BASE/'handoff.o','2f667d698463291f6e38e9535210dead3262ef571575aa10c8b97beccd9aebb6')
    sdk = ps2dev/'ps2sdk'
    cc = ps2dev/'ee/bin/mips64r5900el-ps2-elf-gcc'
    flags = ['-D_EE','-G0','-O2','-Wall','-Wextra','-Werror','-DPSBBN_BOOT_BUILD',
             '-DPSBBN_FAST_BOOT','-DPSBBN_SOUND_BUILD','-DPSBBN_NEXUS_MMCE_CARD','-DPSBBN_NEXUS_MMCE_DEV9']
    includes = [sdk/'ee/include',sdk/'common/include',ref/'include',ref/'vendor/common',WORK.parent/'mmce',ref/'src']
    subprocess.run([cc,*flags,*['-I'+str(p) for p in includes],'-c','real_image.c','-o','main.o'],cwd=out,check=True)
    target = out/'NEXUS-MMCE.ELF'
    subprocess.run([cc,'-T'+str(BASE/'linkfile'),'-O2','-o',target,BASE/'handoff.o','main.o',BASE/'modules.o',
                    '-L'+str(sdk/'ee/lib'),'-Wl,-zmax-page-size=128','-Wl,--defsym,_stack=0x01f80000',
                    '-Wl,--defsym,_stack_size=0x20000','-ldebug','-lfileXio','-lpatches','-lkernel'],cwd=out,check=True)
    elf = bytearray(target.read_bytes())
    pins = {}
    for name in json.loads((WORK/'dev9-pilot-v01/link-receipt.json').read_text())['embedded_payloads']:
        original = module(prior,name)
        assert module(elf,name) == original
        if name == 'linux_kernel':
            at,size = embedded(elf,b'linux_kernel')
            elf[at:at+size] = quiet_kernel(original)
        pins[name] = digest(module(elf,name))
    assert b'virtual_tests\0' not in elf and b'graphics quiet\0' in elf
    target.write_bytes(elf)
    (out/'receipt.json').write_text(json.dumps(dict(elf_sha256=digest(elf),baseline=OLD_ELF,payloads=pins),indent=2))


def load_program(elf):
    entry, offset = struct.unpack_from('<II', elf, 24)
    stride, count = struct.unpack_from('<HH', elf, 42)
    loads = []
    for i in range(count):
        kind, start, va, pa, size, mem, flags, align = struct.unpack_from('<8I', elf, offset+i*stride)
        if kind == 1:
            loads.append((va, pa, mem, flags, align, elf[start:start+size]))
    assert loads
    return entry, loads


if __name__ == '__main__':
    ref, sdk = (Path(arg).resolve() for arg in sys.argv[1:3])
    if sys.argv[3:] == ['--v15']:
        with TemporaryDirectory() as tmp:
            build(ref, sdk, Path(tmp))
            baseline = checked(OUT/'NEXUS-MMCE.ELF','6a3866dff4c358ef68d0d5a87947587a0a736078b61759e344ac17114d315712')
            # The linker records the output path in non-loadable DWARF.
            assert load_program((Path(tmp)/'NEXUS-MMCE.ELF').read_bytes()) == load_program(baseline)
        build(ref, sdk, WORK/'live-library-v15-4g', fast_crc=True)
    elif len(sys.argv) == 3:
        build(ref, sdk)
    else:
        sys.exit('Expected reference directory and PS2DEV directory, optionally --v15')
