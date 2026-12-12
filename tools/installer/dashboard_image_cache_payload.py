"""Build the batched writer into the current sine-table dashboard."""
import json
import struct

from dashboard_startup_payload import ROOT, run, sha, wsl_path

BASE_SHA = '29f14a889b4cd7048c91d820345f2b90e09cf5f93e6b0b8965079b0b48f0e517'
WRITER_SHA = '4ac34727df55a068350dc92a7675587021f4f3f319eaba3c9b515dad37f53135'
ENTRY, CLEANUP, FINISH = 0x58bf68, 0x58c36c, 0x58c4c8


def build(original, output):
    if sha(original) != BASE_SHA or sha(original[0x18bb48:0x18bb48+2804]) != WRITER_SHA:
        raise ValueError('Expected the verified sine-table dashboard and original image-cache writer')
    output.mkdir(parents=True, exist_ok=True)
    flags = ['-march=r5900', '-msingle-float', '-mabi=32', '-mno-abicalls', '-fno-pic',
             '-fno-pie', '-G0', '-ffreestanding', '-fno-stack-protector', '-Os', '-Wall', '-Wextra', '-Werror']
    for suffix, obj in [('c', 'writer.o'), ('S', 'entry.o')]:
        run('mipsel-linux-gnu-gcc', *flags, '-c', wsl_path(ROOT / f'src/dashboard_image_cache.{suffix}'),
            '-o', wsl_path(output / obj))
    script = output / 'writer.ld'
    script.write_text(f'cache_cleanup = {CLEANUP:#x}; cache_finish = {FINISH:#x};\n'
                      f'SECTIONS {{ .text {ENTRY:#x} : SUBALIGN(4) {{ *(.text.entry) *(.text*) *(.rodata*) }} '
                      '.data : { *(.data* .bss* COMMON) } ASSERT(SIZEOF(.data) == 0, "unexpected state") '
                      '/DISCARD/ : { *(*) } }\n')
    elf = output / 'writer.elf'
    run('mipsel-linux-gnu-ld', '-EL', '-T', wsl_path(script), '-o', wsl_path(elf),
        wsl_path(output/'entry.o'), wsl_path(output/'writer.o'))
    binary = output / 'writer.bin'
    run('mipsel-linux-gnu-objcopy', '-O', 'binary', '-j', '.text', wsl_path(elf), wsl_path(binary))
    payload = binary.read_bytes()
    if ENTRY + len(payload) > CLEANUP or struct.unpack_from('<I', payload)[0] != 0x26450248:
        raise ValueError('Writer exceeds the original loop or has a different entry point')
    patched = bytearray(original)
    index = ENTRY - 0x400000
    patched[index:index+len(payload)] = payload
    (output/'bn').write_bytes(patched)
    listing = run('mipsel-linux-gnu-objdump', '-d', wsl_path(elf))
    (output/'writer.asm').write_bytes(listing)
    receipt = dict(baselineDashboardSha256=BASE_SHA, dashboardSha256=sha(patched),
                   upstream='c0ebfd7d051144bd2e365a1cbf4dc18db42c538d', writerBytes=len(payload),
                   writerSha256=sha(payload), replacedAt=hex(ENTRY), maxPixelBytesPerWrite=128*1024)
    (output/'payload.json').write_text(json.dumps(receipt, indent=2)+'\n')
    return receipt
