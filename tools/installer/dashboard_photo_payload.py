"""Build the fixed-point scaler and batched image-cache writer."""
import struct

import dashboard_image_cache_payload as cache
from dashboard_startup_payload import CONTROL_SHA, ROOT, run, sha, wsl_path

WITH_CACHE = '7739c4b10c1e1a18a390f0f92143e1cf491cec2a221c920bef595e26314a33ee'
ENTRY, RETURN = 0x641b8c, 0x642030


def build(original, control, output):
    receipt = cache.build(original, output / 'cache')
    data = bytearray((output/'cache/bn').read_bytes())
    if sha(data) != WITH_CACHE or sha(control) != CONTROL_SHA:
        raise ValueError('Unexpected cache writer or reference dashboard')
    function = slice(0x241ad0, 0x241ad0 + 1428)
    if data[function] != control[function]:
        raise ValueError('Original scaler differs from the verified English control')
    source = output/'entry.S'
    source.write_text('.set noreorder\n.section .text.entry,"ax",@progbits\n'
                      'lw $a0,288($sp)\njal nx_scale_photo\nlw $a1,292($sp)\n'
                      'j original_return\nnop\n')
    flags = ['-Os','-march=r5900','-msingle-float','-mabi=32','-mno-abicalls','-fno-pic',
             '-fno-pie','-G0','-ffreestanding','-fno-stack-protector','-Wall','-Wextra','-Werror']
    for path, obj in [(source,'entry.o'), (ROOT/'src/dashboard_photo_scale.c','scaler.o')]:
        run('mipsel-linux-gnu-gcc', *flags, '-c', wsl_path(path), '-o', wsl_path(output/obj))
    ld = output/'scaler.ld'
    ld.write_text(f'original_return = {RETURN:#x}; SECTIONS {{ .text {ENTRY:#x} : SUBALIGN(4) '
                  '{ *(.text.entry) *(.text*) *(.rodata*) } /DISCARD/ : { *(*) } }\n')
    elf, binary = output/'scaler.elf', output/'scaler.bin'
    run('mipsel-linux-gnu-ld','-EL','-T',wsl_path(ld),'-o',wsl_path(elf),
        wsl_path(output/'entry.o'),wsl_path(output/'scaler.o'))
    run('mipsel-linux-gnu-objcopy','-j','.text','-O','binary',wsl_path(elf),wsl_path(binary))
    payload = binary.read_bytes()
    if len(payload) > RETURN - ENTRY or struct.unpack_from('<I',payload)[0] != 0x8fa40120:
        raise ValueError(f'Scaler placement failed ({len(payload)} bytes)')
    data[ENTRY-0x400000:ENTRY-0x400000+len(payload)] = payload
    # The original epilogue forces success. Return the native helper's status.
    assert struct.unpack_from('<I',data,0x242058)[0] == 0x00001021
    struct.pack_into('<I',data,0x242058,0)
    (output/'scaler.asm').write_bytes(run('mipsel-linux-gnu-objdump','-d',wsl_path(elf)))
    return bytes(data), dict(upstream='5f6a7ed625c6324e1f4ec04cb398c7d08b260317',
                             dashboardSha256=sha(data), scalerSha256=sha(payload),
                             scalerBytes=len(payload), cacheWriter=receipt)
