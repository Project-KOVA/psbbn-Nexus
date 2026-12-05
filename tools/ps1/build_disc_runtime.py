"""Build the separate disc-set preview from the existing pinned PS1 inputs."""
import json
from pathlib import Path
import shutil
import subprocess
import sys

import adapt_core
import prepare_core

ROOT = prepare_core.ROOT
OUT = ROOT / 'build/ps1-disc-set-v01/runtime'


def main():
    OUT.parent.mkdir(exist_ok=True)
    prepare_core.OUT = adapt_core.OUT = OUT
    prepare_core.main()
    adapt_core.main()
    subprocess.run([
        'docker', 'run', '--rm', '--network', 'none', '--read-only', '--tmpfs', '/tmp',
        '--mount', f'type=bind,source={ROOT},target=/nexus,readonly',
        '--mount', f'type=bind,source={OUT},target=/nexus/{OUT.relative_to(ROOT).as_posix()}',
        '-w', '/nexus', prepare_core.IMAGE, 'sh', 'tools/ps1/build_core.sh',
        OUT.relative_to(ROOT).as_posix(), 'disc-set',
    ], check=True)
    lib = ROOT / 'build/ps1-library-v01'
    # Preserve the immutable export manifest referenced by adapter.json.
    export = OUT/'core-export-inputs.json'
    (OUT/'inputs.json').rename(export)
    manifest = json.loads(export.read_text())
    manifest.update(core_export_manifest=export.name,core_sources=manifest['sources'], disc_swap_enabled=True,
                    sqlite_sources=json.loads((lib/'inputs.json').read_text())['sqlite_sources'])
    (OUT/'inputs.json').write_text(json.dumps(manifest,indent=2)+'\n')
    (OUT/'generated').mkdir()
    build_worker()


def build_worker(physical_cards=0):
    lib = ROOT / 'build/ps1-library-v01'
    digest = prepare_core.digest(OUT/'psxcore/build/runtime/psxcore.elf')
    frame = json.loads((lib/'inputs.json').read_text())['frame']['sha256']
    (OUT/'generated/nexus_ps1_runtime.h').write_text(
        f'#define NX_PS1_EXPECTED_CORE "{digest}"\n#define NX_PS1_FRAME_SHA256 "{frame}"\n'
        f'#define NX_PS1_PHYSICAL_CARD_RUNTIME {int(physical_cards)}\n')
    if not (OUT/'worker/sqlite2').exists():
        shutil.copytree(lib/'worker/sqlite2',OUT/'worker/sqlite2')
    subprocess.run([sys.executable, str(ROOT/'tools/ps1/build_library_worker.py'), str(OUT)],check=True)


if __name__ == '__main__':
    main()
