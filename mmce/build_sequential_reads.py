"""Build the v16 side-by-side launcher for the verified 4 GiB v15 image."""
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

from build_card_scan import WORK, checked, digest, embedded, module, replace_once
from build_quiet_card import load_program

IOP = WORK/'live-iop-v05'
V15 = WORK/'live-library-v15-4g'
OUT = WORK/'seq-read-v16-4g'
BASE = WORK/'compact-card-v07'
FHI = '0ce18e9e313beb51b315c52dd2d9070704f5a5421788e2ef56ff57522322b7a0'
ELF = '71e2b0e9c9f8c01c63b61d966c088dbd76f1ef842ab42c98e61aa80077add5a2'
IMAGE = '3d2bd878c8e101c376d2384886dc77ed9dca8aae8e42b78cbf5dd359f94af85d'
NAME = 'NEXUS-MMCE-SEQ-READ.ELF'


def prepare(stage, ref):
    for name in ['vendor/common', 'vendor/mmcefhi', 'include']:
        shutil.copytree(IOP/name, stage/name)
    src = stage/'vendor/mmcefhi/src'
    original = checked(src/'mmce_fhi.c','b7f681dc62b131484f36a4d3f1f481711e0aae529e81cf9461f5847e26abee09')
    checked(src/'mmcedrv.c','1a183ae289bb2c26a1c6334d31a5b7f1c5c8fdf224292fd3740474478a8df797')
    regular = checked(ref/'vendor/mmcefhi/src/mmce_fhi.c','054c462ab35abea835f0fdc280d16a194175d1d4c3e71ed1066c9e22edb0415a')
    wire = checked(ref/'vendor/mmcefhi/src/mmcedrv.c','a4f76c863a6ca27077432880c0af1520b7889eb56a9b66e748675446fa31c7cb')
    # Adopt the pinned regular MMCE read path up to the write entry. Preserve
    # the Nexus write and browse implementations, including their semaphore.
    boundary = b'int fhi_write('
    assert regular.count(boundary) == original.count(boundary) == 1
    tail = original[original.index(boundary):]
    tail = replace_once(tail, b'    if (file_handle == FHI_FID_ATA0) invalidate(',
                        b'    ata_position_fd = -1;\n    if (file_handle == FHI_FID_ATA0) invalidate(')
    tail = replace_once(tail, b'    result = browse_card(', b'    ata_position_fd = -1;\n    result = browse_card(')
    return src, regular[:regular.index(boundary)] + tail, wire


def host_check(stage, ref, candidate):
    tests = stage/'tests'
    tests.mkdir(exist_ok=True)
    fixture = checked(ref/'tests/test_fhi_sequence.c','f2179e1cdfac521a8c8d703c2059a513289150a0375d4e44c0ad05ba332c5344')
    # Exercise the exact read/write/close/browse functions with mocked card I/O.
    data = (stage/'vendor/mmcefhi/src/mmce_fhi.c').read_bytes()
    start, end = data.index(b'#include <errno.h>'), data.index(b'int fhi_browse(')
    mocked = b'''#include <errno.h>
struct nx_mmce_browse;
static int browse_card(const struct nx_mmce_browse *q, struct nx_mmce_browse *r, int unit)
{ (void)q; (void)r; (void)unit; assert(locked); remote_position += 11; return 0; }
'''
    (tests/'model-driver.c').write_bytes(data[:start]+mocked+data[end:])
    fixture = fixture.replace(b'static void WaitSema', b'static int WaitSema').replace(
        b'!locked); locked = 1; }', b'!locked); locked = 1; return 0; }')
    fixture = fixture.replace(b'(REUSED_POSITION_SEEKS ? 32 : 1)',b'32')
    fixture = fixture.replace(b'check_write(1, 1); assert(seeks == before + REUSED_POSITION_SEEKS);',
                              b'check_write(1, 1); assert(seeks == before + 1);')
    fixture = fixture.replace(b'before + REUSED_POSITION_SEEKS + 1', b'before + 2')
    at = b'    for (i = 0; i < 10000; ++i)'
    fixture = replace_once(fixture, at, b'''    check_read(0, 1); before = seeks;
    assert(!fhi_browse(NULL, NULL));
    check_read(1, 1); assert(seeks == before + 1);
    reset(); check_write(0, 1); before = seeks;
    check_read(1, 1); assert(seeks == before + 1);
    reset();
'''+at)
    # Last 128 KiB of this hardware profile's 4 GiB image.
    fixture = fixture.replace(b'#define BASE 8388608u', b'#define BASE 8388352u').replace(b'7ULL *', b'4ULL *')
    (tests/'sequence.c').write_bytes(fixture)
    flags = ['-fsanitize=address,undefined','-fno-omit-frame-pointer','-Wall','-Wextra','-Werror',
             '-Wno-sign-compare','-Wno-missing-field-initializers','-Iinclude','-Ivendor/common',
             '-Ivendor/mmcefhi/include','-DFHI_IMPLEMENTATION="model-driver.c"']
    if not candidate:
        flags.append('-DFHI_SEQUENCE_BASELINE')
    subprocess.run(['gcc','-std=c11','-O2',*flags,'tests/sequence.c','-o','tests/sequence'],cwd=stage,check=True)
    subprocess.run([tests/'sequence'],check=True)
    if candidate:
        (tests/'wire.py').write_bytes(checked(ref/'tests/test_mmce_read_wire.py','2b0862c51c965f212303ca7fefac47cd13409804482cf35dbdc10bcb24aa6866'))
        subprocess.run([sys.executable, tests/'wire.py'],check=True)


def driver(ref, test_only=False):
    OUT.mkdir(exist_ok=True)
    for candidate in [False, True]:
        with TemporaryDirectory() as tmp:
            stage = Path(tmp)
            src, adapted, wire = prepare(stage, ref)
            if candidate:
                (src/'mmce_fhi.c').write_bytes(adapted)
                (src/'mmcedrv.c').write_bytes(wire)
            if test_only:
                host_check(stage, ref, candidate)
                continue
            (stage/'build').mkdir()
            log = OUT/('candidate-build.log' if candidate else 'control-build.log')
            with log.open('wb') as f:
                subprocess.run(['make','-C',stage/'vendor/mmcefhi'],stdout=f,stderr=subprocess.STDOUT,check=True)
            built = stage/'build/mmcefhi.irx'
            if candidate:
                shutil.copyfile(built,OUT/'mmcefhi.irx')
            else:
                checked(built,FHI)


def launcher(sdk, base_zip, dist):
    import hashlib
    with base_zip.open('rb') as f:
        assert hashlib.file_digest(f,'sha256').hexdigest() == '3758019a2b39929e38b957149167dad2af4666bcbe7c190b4b581cc0ebbe5faf'
    receipt = json.loads((V15/'package-receipt.json').read_bytes())
    assert receipt['members']['PSBBN/psbbn.img'] == IMAGE
    with ZipFile(base_zip) as z:
        prior = z.read('NEXUS-MMCE.ELF')
        assert digest(prior) == ELF and digest(z.read('PSBBN/real-checks.bin')) == receipt['members']['PSBBN/real-checks.bin']
    fhi = (OUT/'mmcefhi.irx').read_bytes()
    assert module(prior,'mmcefhi_irx') == checked(BASE/'mmcefhi_irx.bin',FHI) and digest(fhi) != FHI
    checked(V15/'main.o','d033878a1d011cc8aa126c088cfd8a047a38ee90ec623dbe1e7c2375fa3d8615')
    checked(BASE/'handoff.o','2f667d698463291f6e38e9535210dead3262ef571575aa10c8b97beccd9aebb6')
    checked(BASE/'linkfile','02fdf315527b15de82ab50542af99c6b1df7ff2917e08cc6c81299a49f881d96')
    asm = checked(BASE/'modules.S','983e8de1643012a2db8f0702b7b46ab9ac125b7f374cc5dd4bd2cae76d7f0aa7').replace(b'\r\n',b'\n')
    pins = json.loads((V15/'receipt.json').read_bytes())['payloads']
    cc = sdk/'ee/bin/mips64r5900el-ps2-elf-gcc'
    with TemporaryDirectory() as tmp:
        stage = Path(tmp)
        for name,pin in pins.items():
            data = module(prior,name)
            assert digest(data) == pin
            (stage/(name+'.bin')).write_bytes(data)
        for candidate in (False, True):
            if candidate:
                (stage/'mmcefhi_irx.bin').write_bytes(fhi)
                asm = replace_once(asm,b'size_mmcefhi_irx:\n.word 20025',f'size_mmcefhi_irx:\n.word {len(fhi)}'.encode())
            (stage/'modules.S').write_bytes(asm)
            subprocess.run([cc,'-G0','-c','modules.S','-o','modules.o'],cwd=stage,check=True)
            subprocess.run([cc,'-T'+str(BASE/'linkfile'),'-O2','-o',NAME,BASE/'handoff.o',V15/'main.o',
                            'modules.o','-L'+str(sdk/'ps2sdk/ee/lib'),'-Wl,-zmax-page-size=128',
                            '-Wl,--defsym,_stack=0x01f80000','-Wl,--defsym,_stack_size=0x20000',
                            '-ldebug','-lfileXio','-lpatches','-lkernel'],cwd=stage,check=True)
            elf = (stage/NAME).read_bytes()
            if not candidate:
                assert load_program(elf) == load_program(prior)
        assert module(elf,'mmcefhi_irx') == fhi
        size_label, _ = embedded(elf,b'size_mmcefhi_irx')
        assert struct.unpack_from('<I',elf,size_label) == (len(fhi),)
        magic = struct.pack('<I',0xf1f2f3f4)
        slots = [i for i in range(0,len(fhi)-80+1,4) if fhi[i:i+4] == magic]
        assert len(slots) == 1 and fhi[slots[0]+4:slots[0]+80] == bytes(76)
        assert all(digest(module(elf,n)) == pin for n,pin in pins.items() if n != 'mmcefhi_irx')
    guide = Path(__file__).with_name('SEQUENTIAL-READS-V16.md').read_bytes()
    target = dist/'Nexus-MMCE-4GiB-v16-Sequential-Reads.zip'
    members = {NAME:elf,'READ-ME-FIRST.md':guide}
    with ZipFile(target,'x',ZIP_DEFLATED) as archive:
        for name,data in members.items():
            archive.writestr(name,data)
    with ZipFile(target) as archive:
        assert all(archive.read(name) == data for name,data in members.items())
    record = dict(package=target.name, sha256=digest(target.read_bytes()), elf=digest(elf),
                  driver=digest(fhi), v15_image=IMAGE, other_payloads=len(pins)-1, hardware_tested=False)
    (OUT/'receipt.json').write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps(record))


if __name__ == '__main__':
    action, *args = sys.argv[1:]
    paths = [Path(arg).resolve() for arg in args]
    if action in ('driver', 'test'):
        driver(paths[0], action == 'test')
    elif action == 'launcher':
        launcher(*paths)
    else:
        sys.exit('Expected driver, test or launcher')
