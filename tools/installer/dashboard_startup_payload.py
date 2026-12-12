"""Adapt single-pass keyboard/settings startup to the pinned HDD splash image."""
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BASE_SHA = '5dc907d98d66b7c4821f64fe0badea2f87737ace2f1437ee31418eac78e8f7ba'
CONTROL_SHA = '18eb1e3eb69668ceceecea3296b9a5a6819dc676a2963884803ff8d2cfe6195f'
CODE = 0xb18670
CODE_OFFSET = 0x6c8670
CODE_LIMIT = 0xb19000
STATE = 0xbc0200
GP = 0x100d9910


def sha(data):
    return hashlib.sha256(data).hexdigest()


def wsl_path(path):
    absolute = str(path.resolve()).replace('\\', '/')
    return '/mnt/' + absolute[0].lower() + absolute[2:]


def run(*args):
    return subprocess.check_output(['wsl.exe', '-d', 'Ubuntu-24.04', '--', *map(str, args)], stderr=subprocess.STDOUT)


def pic_call(target):
    return (0x3c190000 | (target >> 16), 0x0c000000 | (target >> 2), 0x37390000 | (target & 65535))


def replace(data, address, expected, new):
    at = address - 0x400000
    if struct.unpack_from(f'<{len(expected)}I', data, at) != expected:
        raise ValueError(f'Unexpected original instructions at {address:#x}')
    struct.pack_into(f'<{len(new)}I', data, at, *new)


def build(original, control, output):
    if sha(original) != BASE_SHA:
        raise ValueError('Expected the current HDD splash-handoff dashboard')
    if sha(control) != CONTROL_SHA:
        raise ValueError('Unexpected verified English control')
    output.mkdir(parents=True, exist_ok=True)
    for start, end in ((0x4b7778, 0x4b7890), (0x48fc70, 0x48fcdc),
                       (0x519330, 0x519340), (0x4badb8, 0x4badf4), (0x4bafe8, 0x4baff4)):
        if original[start-0x400000:end-0x400000] != control[start-0x400000:end-0x400000]:
            raise ValueError(f'Startup input differs from control at {start:#x}')
    (output / 'textim-init.bin').write_bytes(original[0xb7778:0xb7890])
    linker = output / 'startup.ld'
    linker.write_text(f'SECTIONS {{ .text {CODE:#x} : {{ *(.text .text.*) *(.rodata .rodata.*) }} '
                      f'.bss {STATE:#x} (NOLOAD) : {{ *(.bss .bss.* COMMON) state_end = .; }} '
                      '/DISCARD/ : { *(*) } }\n')
    compiler = ['mipsel-linux-gnu-gcc', '-std=gnu99', '-Os', '-march=r5900', '-msingle-float',
                '-mabi=32', '-mno-abicalls', '-fno-pic', '-fno-pie', '-fno-builtin', '-ffreestanding',
                '-fno-stack-protector', '-G0', '-Wall', '-Wextra', '-Werror']
    (output / 'compile.log').write_bytes(run(*compiler, '-c', wsl_path(ROOT / 'src/dashboard_startup.c'),
                                            '-o', wsl_path(output / 'startup.o')))
    run('mipsel-linux-gnu-as', '-march=r5900', '-I', wsl_path(output), '-o', wsl_path(output / 'calls.o'),
        wsl_path(ROOT / 'src/dashboard_startup.S'))
    elf = output / 'startup.elf'
    run('mipsel-linux-gnu-ld', '-EL', '-T', wsl_path(linker), '-o', wsl_path(elf),
        wsl_path(output / 'startup.o'), wsl_path(output / 'calls.o'))
    symbols = {name: int(address, 16) for address, _, name in
               (line.split() for line in run('mipsel-linux-gnu-nm', '--defined-only', wsl_path(elf)).decode().splitlines())}
    binary = output / 'startup.bin'
    run('mipsel-linux-gnu-objcopy', '-j', '.text', '-O', 'binary', wsl_path(elf), wsl_path(binary))
    payload = bytearray(binary.read_bytes())
    if CODE + len(payload) > CODE_LIMIT or symbols['state_end'] > STATE + 64:
        raise ValueError(f'Startup payload exceeds reserved padding: {len(payload)} bytes')
    init_at = symbols['nx_keyboard_init'] - CODE
    if struct.unpack_from('<3I', payload, init_at) != (0x3c1c0fc2, 0x279c2198, 0x0399e021):
        raise ValueError('Unexpected copied TextIM GP setup')
    displacement = GP - symbols['nx_keyboard_init']
    struct.pack_into('<3I', payload, init_at, 0x3c1c0000 | ((displacement + 0x8000) >> 16),
                     0x279c0000 | (displacement & 65535), 0x0399e021)
    if struct.unpack_from('<3I', payload, init_at + 0xe0) != (0x8f99804c, 0x27399430, 0x0320f809):
        raise ValueError('Unexpected copied TextIM keymap call')
    struct.pack_into('<3I', payload, init_at + 0xe0, 0, 0, 0)
    binary.write_bytes(payload)
    run('mipsel-linux-gnu-objcopy', '--update-section', '.text=' + wsl_path(binary), wsl_path(elf))
    listing = run('mipsel-linux-gnu-objdump', '-d', wsl_path(elf)).decode()
    if re.search(r'\b(?:ldc1|sdc1|\w+\.d)\b', listing):
        raise ValueError('Unsupported double-precision instructions')
    (output / 'startup.asm').write_text(listing)

    data = bytearray(original)
    phoff = struct.unpack_from('<I', data, 28)[0]
    rx = phoff + 6 * 32
    rw = phoff + 7 * 32
    if struct.unpack_from('<8I', data, rx) != (1, 0x6b0000, 0xb00000, 0xb00000, 0x18664, 0x18664, 5, 4096):
        raise ValueError('Unexpected final RX segment')
    if struct.unpack_from('<8I', data, rw) != (1, 0x6c9000, 0xb40000, 0xb40000, 0x3ec, 0x801c4, 6, 4096):
        raise ValueError('Unexpected final RW segment')
    if any(data[CODE_OFFSET:CODE_OFFSET+len(payload)]):
        raise ValueError('Startup payload overlaps existing executable data')
    data[CODE_OFFSET:CODE_OFFSET+len(payload)] = payload
    struct.pack_into('<II', data, rx + 16, CODE + len(payload) - 0xb00000, CODE + len(payload) - 0xb00000)
    struct.pack_into('<I', data, rw + 20, symbols['state_end'] - 0xb40000)
    replace(data, 0x4badb8, (0x8f990fb4, 0x0320f809, 0), pic_call(symbols['nx_first_settings']))
    replace(data, 0x4bafe8, (0x8f990fb4, 0x0320f809, 0), pic_call(symbols['nx_next_settings']))
    replace(data, 0x4badc8, (0x8f99c374, 0x0320f809, 0), pic_call(0x4b9430))
    replace(data, 0x4badd8, (0x8f99d4dc, 0x0320f809, 0), (0, 0, 0))
    replace(data, 0x4bade8, (0x8f99c374, 0x0320f809, 0), pic_call(symbols['nx_finish_keyboard']))
    replace(data, 0x519330, (0x3c1c0fbc, 0x279c05e0, 0x0399e021, 0x27bdffb0),
            (0x08000000 | (symbols['nx_timed_pad'] >> 2), 0, 0, 0))
    (output / 'bn').write_bytes(data)
    receipt = dict(baselineDashboardSha256=BASE_SHA, dashboardSha256=sha(data), payloadSha256=sha(payload),
                   payloadBytes=len(payload), symbols=symbols,
                   sourceSha256={str(p.relative_to(ROOT)):sha(p.read_bytes()) for p in
                                 (ROOT / 'src/dashboard_startup.c', ROOT / 'src/dashboard_startup.S', Path(__file__))},
                   upstream='ffacb0dd50413b60416e55189ac451201d3c96f7')
    (output / 'build.json').write_text(json.dumps(receipt, indent=2)+'\n')
    return receipt
