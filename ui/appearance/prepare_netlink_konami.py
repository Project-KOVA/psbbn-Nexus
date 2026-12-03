"""Stage the private Konami-backed NetLink experiment on an ordinary disk image."""

import argparse
from hashlib import file_digest, sha256
import json
import os
from pathlib import Path
import re
import shutil
import sys

from netlink_konami import build, stage_menu
from netlink_pages import BASE, TOP


APP_IMAGE_SHA256 = '0edb99203e5afafc8fd4b954d23f6f9c99eea42839d0f3088c02656cb4a0ec6c'
DASHBOARD_SHA256 = '247ddcd1c5f508d7617e35b566dc6d8254fcfba4e4184bddfbf5b0093239bead'
TOP_SHA256 = '1d557f6094878d8c16a636abd1535cc6f2a11fe773711f755021e3be178ee093'
ICON_SHA256 = '057e76b0cc6136b2bfef5a6babde005b0f39f82b27a2a6d38a178d95bf623849'


def stage(workspace, sony):
    appearance = workspace / 'ui/appearance'
    sys.path.insert(0, str(appearance))
    from prepare_apps_channel import inventory
    from prepare_preview import (CHUNK, DASHBOARD_OFFSET, EXT2_BYTES, Ext2Reader,
                                 copy_range, filesystem_check, wsl, wsl_path)

    source = appearance / 'build/apps-channel-v02'
    previous = sony / 'build/netlink-preview-v05'
    output = sony / 'build/netlink-konami-v01'
    output.mkdir(parents=True, exist_ok=True)
    assets = output / 'assets'
    disk = output / 'appearance.img'
    partition = output / 'staged-dashboard.ext2'
    if partition.exists():
        raise FileExistsError(partition)
    if (output / 'fixture.json').exists():
        raise FileExistsError('The Konami-backed preview already has a build receipt')
    archive = workspace / 'private/legacy-staging/local-channels-v01/channel-tree/konami-psbb.net'
    rows = build(archive, sony / 'services/ps2-netlink', assets)
    icon = (previous / 'assets/icon.tm2').read_bytes()
    if sha256(icon).hexdigest() != ICON_SHA256:
        raise ValueError('Unexpected NetLink channel icon')
    (assets / 'icon.tm2').write_bytes(icon)

    source_image = source / 'appearance.img'
    clone_receipt = output / 'source-sha256.txt'
    with source_image.open('rb') as stream:
        baseline = Ext2Reader(stream, DASHBOARD_OFFSET, EXT2_BYTES)
        before = inventory(baseline)
        top = baseline.contents(baseline.lookup(TOP))
        if before['/bn/bn']['sha256'] != DASHBOARD_SHA256 or sha256(top).hexdigest() != TOP_SHA256:
            raise ValueError('Unexpected Apps dashboard baseline')
        if not disk.exists():
            stream.seek(0)
            mask = bytes(CHUNK)
            allocation = sum(len(block) for block in iter(lambda: stream.read(CHUNK), b'')
                             if block != mask[:len(block)])
            reserve = 2 * EXT2_BYTES + 384 * 1024**2
            if shutil.disk_usage(output).free < allocation + reserve:
                raise OSError(f'Need {allocation + reserve} bytes for the preview and staging')
            stream.seek(0)
            origin = copy_range(stream, disk, source_image.stat().st_size)
            clone_receipt.write_text(origin + '\n')
        if clone_receipt.read_text().strip() != APP_IMAGE_SHA256:
            raise ValueError('Unexpected origin for the cloned image')
        with disk.open('rb') as candidate:
            installed = inventory(Ext2Reader(candidate, DASHBOARD_OFFSET, EXT2_BYTES))
            extra = set(installed) - set(before)
            if (any(installed.get(name) != value for name, value in before.items())
                    or any(not name.startswith(('/bn/cache/default/', '/cache/imcache')) for name in extra)):
                raise ValueError('The clone no longer contains the original dashboard files')
        stream.seek(DASHBOARD_OFFSET)
        copy_range(stream, partition, EXT2_BYTES)

    top_file = output / 'top.xml'
    top_file.write_bytes(stage_menu(top))
    files = {TOP: top_file, **{f'{BASE}/{path.relative_to(assets).as_posix()}': path
                             for path in assets.rglob('*') if path.is_file()}}
    directories = sorted((f'{BASE}/{path.relative_to(assets).as_posix()}'
                          for path in assets.rglob('*') if path.is_dir()),
                         key=lambda value: (value.count('/'), value))
    commands = [f'mkdir {BASE}', *(f'mkdir {path}' for path in directories), f'rm {TOP}']
    for name, path in files.items():
        mode = before.get(name, {'mode': 0o100644})['mode']
        commands.extend((f'write "{wsl_path(path)}" {name}', f'set_inode_field {name} mode 0{mode:o}'))
    batch = output / 'install.debugfs'
    batch.write_text('\n'.join(commands) + '\n', encoding='ascii')
    result = wsl('debugfs', '-w', '-f', wsl_path(batch), wsl_path(partition))
    (output / 'debugfs.log').write_bytes(result.stdout + result.stderr)
    if result.returncode or re.search(rb'not found|Usage:|Invalid argument|already exists|No space', result.stderr, re.I):
        raise RuntimeError(f'Dashboard staging failed. See {output / "debugfs.log"}')
    filesystem_check(partition, output / 'staged-fsck.log')

    with partition.open('rb') as staged:
        reader = Ext2Reader(staged, 0, EXT2_BYTES)
        expected = inventory(reader)
        if set(expected) != set(before) | set(files) or any(expected[name] != value for name, value in before.items() if name != TOP):
            raise ValueError('The staging filesystem changed unrelated files')
        for name, path in files.items():
            if reader.contents(reader.lookup(name)) != path.read_bytes():
                raise ValueError(f'Incorrect staged file: {name}')
        staged.seek(0)
        with disk.open('r+b') as candidate:
            candidate.seek(DASHBOARD_OFFSET)
            shutil.copyfileobj(staged, candidate, CHUNK)
            candidate.flush()
            os.fsync(candidate.fileno())
            if inventory(Ext2Reader(candidate, DASHBOARD_OFFSET, EXT2_BYTES)) != expected:
                raise ValueError('Staged dashboard readback failed')
            candidate.seek(0)
            final_hash = file_digest(candidate, 'sha256').hexdigest()
    partition.unlink()

    emulator = output / 'emulator'
    if not emulator.exists():
        shutil.copytree(previous / 'emulator', emulator, ignore=shutil.ignore_patterns(
            '*.pdb', 'crash-*', 'logs', 'cache', 'snaps', 'sstates', 'memcards', 'videos'))
    settings = (source / 'interactive-review.ini').read_text()
    settings, count = re.subn(r'(?m)^HddFile = .*$', lambda _: f'HddFile = {disk}', settings)
    if count != 1:
        raise ValueError('Unexpected review profile')
    (emulator / 'inis/PCSX2.ini').write_text(settings)
    shutil.copyfile(source / 'nexus_disk_probe.elf', output / 'nexus_disk_probe.elf')
    receipt = {
        'completed': True, 'source_sha256': APP_IMAGE_SHA256, 'staged_image_sha256': final_hash,
        'dashboard_sha256': DASHBOARD_SHA256, 'files': {name: expected[name]['sha256'] for name in files},
        'preserved_dashboard_files': len(before) - 1, 'mode': 'fixture', 'rows': rows,
        'runtime_tested': False, 'physical_disk_accessed': False,
    }
    (output / 'fixture.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(f'Checked NetLink preview {disk}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('workspace', type=Path, help='Main Nexus checkout with the Apps reference image')
    args = parser.parse_args()
    stage(args.workspace.resolve(), Path(__file__).resolve().parents[2])
