"""Build the v14 Top Menu sound-wait preview from the detached v13 dashboard."""
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

import stage_card_filesystems as fs
from stage_live_scan_v13 import HERE, TOOL, checked, run

BASE = '5b371fb3938ec83755de7bf9b4aed45e18043db4542d6b031cbfdacb86e5af2d'
DASH = 'cd3b6ea880c86001aee47bf80970b0fe37cee4538aeb1dc236a689152e5b731b'
TOP = '398b02f5000208fad5ed5202e6b9dcf6d847838b1e0df2f81969192a88eb8ee0'


def patch_dashboard(original, work):
    binary = bytearray(checked(original, DASH))
    flags = ('-Os -Wall -Werror -march=mips2 -mabi=32 -G0 -mno-abicalls -fno-pic '
             '-fno-pie -fno-stack-protector -ffreestanding -fno-builtin -DNX_V14_SOUND_WAIT').split()
    objects = []
    for name in ('top_menu_timing.S', 'top_menu_timing.c', 'top_menu_clock.S', 'top_menu_sound_wait.c'):
        obj = work / (name + '.o')
        run(TOOL+'gcc', *flags, '-c', HERE/name, '-o', obj)
        objects.append(obj)
    linker = work/'sound.ld'
    linker.write_text('''ENTRY(nx_menu_status)
guest_call = 0xa18930;
nx_startup_wait = 0xbc0238;
SECTIONS {
    . = 0x999180;
    .menu : { *(.text.entry) *(.text*) *(.rodata*) }
    /DISCARD/ : { *(.reginfo) *(.MIPS.abiflags) *(.eh_frame*) *(.pdr) }
}''')
    elf, raw = work/'sound.elf', work/'sound.bin'
    run(TOOL+'ld', '-T', linker, '-o', elf, *objects)
    run(TOOL+'objcopy', '-O', 'binary', '-j', '.menu', elf, raw)
    symbols = subprocess.check_output([TOOL+'nm', '--defined-only', elf], text=True)
    addrs = {name: int(addr, 16) for addr, kind, name in
             (line.split() for line in symbols.splitlines()) if kind == 'T'}
    start = 0x599180
    stub = raw.read_bytes()
    rx, rw = 52+3*32, 52+7*32
    assert addrs['nx_menu_status'] == 0x400000+start
    assert 0x999180 < addrs['nx_top_sound_info'] < 0x999180+len(stub)
    assert struct.unpack_from('<II', binary, rx+16) == (start+400, start+400)
    assert struct.unpack_from('<III', binary, rw+16) == (0x3ec, 0x80238, 6)
    assert struct.unpack_from('<II', binary, 0x59c050) == (0x941844, 0x516460)
    assert binary[0x1168ec:0x1168f0].hex() == '6064260c'
    assert 400 <= len(stub) <= 0x59a000-start and not any(binary[start+400:start+len(stub)])
    binary[start:start+len(stub)] = stub
    struct.pack_into('<II', binary, rx+16, start+len(stub), start+len(stub))
    struct.pack_into('<I', binary, rw+20, 0x80240)
    struct.pack_into('<I', binary, 0x59c054, addrs['nx_top_sound_info'])
    return binary


def stage(work, base):
    with base.open('rb') as stream:
        assert hashlib.file_digest(stream, 'sha256').hexdigest() == BASE
    with TemporaryDirectory(prefix='nx14-') as temp:
        fs.TMP = Path(temp)
        volume = fs.TMP/'dashboard'
        shutil.copyfile(base, volume)
        checked(fs.dump(volume, '/bn/script/top.bnx'), TOP)
        dashboard = patch_dashboard(fs.dump(volume, '/bn/bn'), work)
        fs.replace(volume, '/bn/bn', dashboard, 0o100755)
        result = subprocess.run(['e2fsck', '-fn', volume], capture_output=True)
        (work/'dashboard-fsck.log').write_bytes(result.stdout+result.stderr)
        result.check_returncode()
        with base.open('rb') as a, volume.open('rb') as b, gzip.open(work/'dashboard-blocks.gz', 'wb') as delta:
            for off in range(0, 252<<20, fs.BLOCK):
                block = b.read(fs.BLOCK)
                if block != a.read(fs.BLOCK):
                    delta.write(struct.pack('<Q', (3076<<20)+off)+block)
        receipt = dict(base_dashboard=DASH, signed_top=TOP, base_volume=BASE,
                       dashboard=fs.sha(dashboard), hook=fs.sha((work/'sound.bin').read_bytes()))
        (work/'stage-receipt.json').write_text(json.dumps(receipt, indent=2)+'\n')


if __name__ == '__main__':
    stage(*(Path(arg).resolve() for arg in sys.argv[1:]))
