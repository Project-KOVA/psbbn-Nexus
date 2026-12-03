"""Build the saved-catalog launcher, or reproduce the explicit v03 scan tool."""
import argparse
import json
from pathlib import Path
import struct
import subprocess

from build_sound_resident import WORK, digest, embedded


def checked(path, sha):
    data = path.read_bytes()
    if digest(data) != sha:
        raise ValueError(f"Unexpected build input: {path}")
    return data


def module(elf, name):
    offset, size = embedded(elf, name.encode())
    return elf[offset:offset + size]


def replace_once(data, old, new):
    if data.count(old) != 1:
        raise ValueError(f"Source anchor changed: {old!r}")
    return data.replace(old, new)


COMPACT_SECTORS = 8_388_608


def compact_recovery(driver):
    """Keep the resident recovery IRX and change its one 64-bit image bound."""
    assert digest(driver) == '30ed93ea57c2805bc569a055f29086510e611e67206c14cf6b6db50e7ba7015e'
    # control() stores transaction.bytes = 0x00000001c0000000.
    # The high word is already correct for 4 GiB. Replace its low-word load.
    anchor = struct.pack('<7I', 0x24030001, 0x3c010001, 0xac22a040,
                         0x3c02c000, 0x3c010001, 0xac22a038, 0x3c020000)
    updated = replace_once(driver, anchor, anchor[:12] + struct.pack('<I', 0x3c020000) + anchor[16:])
    assert len(updated) == len(driver)
    return updated


def build(reference, ps2dev, manual_scan=False, compact=False):
    pilot = WORK / 'dev9-pilot-v01'
    out = WORK / ('card-scan-v03' if manual_scan else 'compact-card-v07' if compact else 'live-library-v05')
    out.mkdir(exist_ok=True)
    v02 = checked(WORK / 'sdr-resident-v02/NEXUS-SDR-RESIDENT-V02.ELF',
                  '6b1c9d817f5078efc153bd815272e88541e3a6b3ebba26c0d59f4a2d9b05fc19')
    ref = reference / 'source-tree/experiments/psbbn-mmce'
    for name, sha in {
        'mmce_scan.h': '8cc182202a906c47905987cfb229a23a4c17f247d600f8a9e615bd4399c1f9bb',
        'collection_sync.h': '45a4a54814e4504f9d45ba7493b294b42e4062d6e2ed3b1d73d37be2d8a393d4',
        'boot_handoff.S': '4c862e218c33a5ce3bd20905d9644d2161e007d13520eced4e01b8f124141229',
    }.items():
        checked(ref / 'src' / name, sha)
    source = checked(pilot / 'src/real_image.c',
                     'da5cfa110bd9670d93498cc39be7283c003526969d35666c844b82fb070980b1')
    if manual_scan:
        source = replace_once(source, b'#if defined(PSBBN_COMBINED_BUILD) && !defined(PSBBN_SOUND_BUILD)',
                              b'#if defined(PSBBN_COMBINED_BUILD)')
        title = b'Nexus MMCE card scan v03'
    else:
        title = b'Nexus MMCE 4 GiB v07' if compact else b'Nexus MMCE saved library v05'
        source = replace_once(source, b'#include "mmce_scan.h"\n#include "collection_sync.h"',
                              b'#include "card_journal_recovery.h"')
        start = source.index(b'            stage = perf_begin("scan");')
        end = source.index(b'            if (!sync_ok)', start)
        source = source[:start] + b'            sync_ok = recover_card_journal(selected);\n' + source[end:]
    source = replace_once(source, b'PSBBN MMCE SOUND TEST v0.1', title)
    (out / 'real_image.c').write_bytes(source)
    (out / 'boot_launch.h').write_bytes(checked(pilot / 'src/boot_launch.h',
        '324c9c635cdf6372fdadd0385981f10f5498be9e9aabfd80f5579908fa1f0ab1'))
    sound = checked(WORK / 'sdr-start-trace-v01/prepared/src/sound_start.h',
                    '6291a0c7e290723ce3e13f02f9e40d2e7492a8478cc5ba4bb74dad20f30d68ff')
    (out / 'sound_start.h').write_bytes(replace_once(sound, b'Nexus SDR trace v01', b'Nexus SDR resid v02'))
    names = json.loads((pilot / 'link-receipt.json').read_text())['embedded_payloads']
    payloads = {name: module(v02, name) for name in names}
    if manual_scan:
        donor = checked(reference / 'image/psbbn_boot.elf',
                        '949beab2572a9bda2610050136831753c2e494bf0ec4789c53d10b45f205422c')
        del payloads['mmceman_irx']
        payloads['mmceman_scan_irx'] = module(donor, 'mmceman_scan_irx')
    else:
        for name, filename, pin in [
            ('linux_kernel','mmce-library-kernel-v05/vmlinux','573c6c358689c47106811087a78589152914a2314c6a93d859186202c1ddf78c'),
            ('mmcefhi_irx','live-iop-v05/build/mmcefhi.irx','0ce18e9e313beb51b315c52dd2d9070704f5a5421788e2ef56ff57522322b7a0'),
            ('block_rpc_irx','live-iop-v05/build/block_rpc.irx','ee01170b9c14349847b992cdc698ef056de43a3772e380dfc5a736f91ca77ebb'),
        ]:
            payloads[name]=checked(WORK/filename,pin)
    if compact:
        assert not manual_scan
        # Keep the reference untouched. real_image.c and boot_launch.h both
        # resolve this checked local header before the reference include path.
        header = checked(ref / 'include/real_checks.h',
                         'a9e64b92787a4bee62f35efb2f9a1ff49d143435ad57107af58bf25a1c100184')
        header = replace_once(header, b'#define REAL_SECTORS 14680064U',
                              f'#define REAL_SECTORS {COMPACT_SECTORS}U'.encode())
        (out / 'real_checks.h').write_bytes(header)
        source = replace_once(source, b'"7 GiB image size", "File reads >4 GiB"',
                              b'"4 GiB image size", "Sampled image reads"')
        (out / 'real_image.c').write_bytes(source)
        payloads['collection_ata_irx'] = compact_recovery(payloads['collection_ata_irx'])
    asm = ['.data']
    for name, data in payloads.items():
        (out / (name + '.bin')).write_bytes(data)
        asm.extend(['.p2align 6', '.global ' + name, '.type ' + name + ', @object', name + ':',
                    f'.incbin "{name}.bin"', f'.size {name}, .-{name}', '.p2align 4',
                    '.global size_' + name, 'size_' + name + ':', '.word ' + str(len(data))])
    (out / 'modules.S').write_text('\n'.join(asm) + '\n')
    sdk = ps2dev / 'ps2sdk'
    link = (sdk / 'ee/startup/linkfile').read_bytes().replace(b'\r\n', b'\n').replace(b'0x00100000', b'0x01000000')
    if digest(link) != '02fdf315527b15de82ab50542af99c6b1df7ff2917e08cc6c81299a49f881d96':
        raise ValueError('Unexpected linker script')
    (out / 'linkfile').write_bytes(link)
    cc = ps2dev / 'ee/bin/mips64r5900el-ps2-elf-gcc'
    def compile(*args):
        subprocess.run([cc, *args], cwd=out, check=True)
    includes = [sdk / 'ee/include', sdk / 'common/include', ref / 'include',
                ref / 'vendor/common', WORK.parent / 'mmce', ref / 'src']
    flags = ['-D_EE', '-G0', '-O2', '-Wall', '-Wextra', '-Werror', '-DPSBBN_BOOT_BUILD',
             '-DPSBBN_SOUND_BUILD', '-DPSBBN_NEXUS_MMCE_CARD', '-DPSBBN_NEXUS_MMCE_DEV9',
             *['-I' + str(i) for i in includes]]
    for src, obj in [('real_image.c', 'main.o'), (ref / 'src/boot_handoff.S', 'handoff.o'), ('modules.S', 'modules.o')]:
        compile(*flags, '-c', src, '-o', obj)
    output = out / ('NEXUS-MMCE-SCAN-V03.ELF' if manual_scan else 'NEXUS-MMCE.ELF')
    compile('-Tlinkfile', '-O2', '-o', output, 'handoff.o', 'main.o', 'modules.o', '-L' + str(sdk / 'ee/lib'),
            '-Wl,-zmax-page-size=128', '-Wl,--defsym,_stack=0x01f80000', '-Wl,--defsym,_stack_size=0x20000',
            '-ldebug', '-lfileXio', '-lpatches', '-lkernel')
    result = output.read_bytes()
    for name, data in payloads.items():
        assert module(result, name) == data, name
        offset, _ = embedded(result, ('size_' + name).encode())
        assert struct.unpack_from('<I', result, offset)[0] == len(data), name
    assert title in result and b'Nexus SDR resid v02' in result
    if manual_scan:
        assert module(v02, 'mmceman_irx') not in result
    else:
        for marker in (b'scan_mmce_games', b'sync_collection', b'MMCE game inventory', b'MMCE game:'):
            assert marker in v02 and marker not in result, marker
        assert b'Checking collection journal before opening saved library' in result
    receipt = dict(elf_sha256=digest(result), manual_scan=manual_scan,
                   unchanged_v02_payloads=sum(module(v02,n)==payloads.get(n) for n in names), hardware_tested=False)
    if compact:
        prior = checked(WORK / 'live-library-v05/NEXUS-MMCE.ELF',
                        'c6f071bd6e5ca4cda983c3ad9231e0e30e36a2edce24ea9dde82b3cd28c178e1')
        assert all(module(prior, n) == data for n, data in payloads.items() if n != 'collection_ata_irx')
        receipt.update(sectors=COMPACT_SECTORS, unchanged_v06_payloads=len(payloads)-1,
                       recovery_sha256=digest(payloads['collection_ata_irx']))
    if manual_scan:
        receipt['mmceman_scan_sha256'] = digest(payloads['mmceman_scan_irx'])
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(receipt)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('reference', type=Path)
    parser.add_argument('ps2dev', type=Path)
    variant = parser.add_mutually_exclusive_group()
    variant.add_argument('--manual-scan', action='store_true', help='rebuild the separate v03 diagnostic ELF')
    variant.add_argument('--compact', action='store_true', help='build the 4 GiB v07 MMCE launcher')
    opts = parser.parse_args()
    build(opts.reference.resolve(), opts.ps2dev.resolve(), opts.manual_scan, opts.compact)
