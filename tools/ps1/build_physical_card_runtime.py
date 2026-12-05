"""Build Nexus's card snapshot runtime from an exact local PsxCore snapshot."""
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys

import adapt_core
import build_disc_runtime
import prepare_core

ROOT = prepare_core.ROOT
BUILD = ROOT / 'build/ps1-card-defaults-v01'
RUNTIME = BUILD / 'runtime'


def main(snapshot):
    pins = json.loads((snapshot / 'snapshot.json').read_text(encoding='utf-8-sig'))
    if pins['revision'] != prepare_core.PIN:
        raise ValueError('Card snapshot must use the pinned PsxCore revision')
    required = {'runtime/file_storage.c', 'iop/cardread/cardread.c', 'iop/filebridge/card_commit.c'}
    if not required <= pins['sources'].keys():
        raise ValueError('Card snapshot inputs are incomplete')
    for name, expected in pins['sources'].items():
        if PurePosixPath(name).is_absolute() or '..' in PurePosixPath(name).parts or '\\' in name:
            raise ValueError(name)
        if prepare_core.digest(snapshot / name) != expected:
            raise ValueError(f'Card snapshot hash mismatch: {name}')
    BUILD.mkdir(exist_ok=True)
    prepare_core.OUT = adapt_core.OUT = build_disc_runtime.OUT = RUNTIME
    prepare_core.main()
    manifest_path = RUNTIME / 'inputs.json'
    manifest = json.loads(manifest_path.read_text())
    for name in pins['sources']:
        target = RUNTIME / 'psxcore' / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(snapshot / name, target)
    manifest['sources'].update(pins['sources'])
    manifest.update(card_snapshot=pins, igr_enabled=False, disc_swap_enabled=True)
    manifest_path.write_text(json.dumps(manifest, indent=2) + '\n')
    adapt_core.main()
    subprocess.run([
        'docker', 'run', '--rm', '--network', 'none', '--read-only', '--tmpfs', '/tmp',
        '--mount', f'type=bind,source={ROOT},target=/nexus,readonly',
        '--mount', f'type=bind,source={RUNTIME},target=/nexus/{RUNTIME.relative_to(ROOT).as_posix()}',
        '-w', '/nexus', prepare_core.IMAGE, 'sh', 'tools/ps1/build_core.sh',
        RUNTIME.relative_to(ROOT).as_posix(), 'physical-card',
    ], check=True)
    shutil.copyfile(manifest_path, RUNTIME / 'core-export-inputs.json')
    library_inputs = ROOT / 'build/ps1-library-v01/inputs.json'
    manifest['sqlite_sources'] = json.loads(library_inputs.read_text())['sqlite_sources']
    manifest['core_sources'] = manifest['sources']
    manifest['core_export_manifest'] = 'core-export-inputs.json'
    manifest_path.write_text(json.dumps(manifest, indent=2) + '\n')
    (RUNTIME / 'generated').mkdir()
    build_disc_runtime.build_worker(physical_cards=3)
    core = RUNTIME / 'psxcore/build/runtime/psxcore.elf'
    (RUNTIME / 'capabilities').write_text(f'NXP6\n{prepare_core.digest(core)}\n', newline='\n')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
