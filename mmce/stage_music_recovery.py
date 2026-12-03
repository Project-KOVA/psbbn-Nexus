"""Stage the Music recovery successor to the verified 4 GiB v15 card."""

import argparse
from pathlib import Path
import subprocess
import sys

from stage_fast_boot_v15 import BASE_BN, stage_volumes
import stage_card_filesystems as fs

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/installer'))
from music_refresh_payload import PLAYER, WORKER, boot_launcher, recovery_binaries

V15_ZIP = '3758019a2b39929e38b957149167dad2af4666bcbe7c190b4b581cc0ebbe5faf'
V15_RC = 'dd1e0ae31eb22ca342bc55717f5a6a0dd4f861f3cae293a284840c47fb0ef6be'
RC = '/etc/rc.d/rc.bn'
OUT = ROOT / 'build/live-library-music-recovery-4g'


def stage(archive, work=OUT):
    payloads = recovery_binaries(ROOT, work / 'music', work / 'player', b'/dev/hdc\0')

    def edit(name, volume):
        if name == 'root':
            original = fs.dump(volume, RC)
            assert fs.sha(original) == V15_RC
            script = boot_launcher(original)
            subprocess.run(['sh', '-n'], input=script, check=True)
            fs.replace(volume, RC, script, 0o100755)
            return {'rc_bn': fs.sha(script)}

        assert fs.sha(fs.dump(volume, '/bn/bn')) == BASE_BN
        for path in (WORKER, PLAYER):
            fs.replace(volume, path, payloads[path], 0o100755)
        return {'dashboard': BASE_BN, 'music': {path: fs.sha(data) for path, data in payloads.items()}}

    stage_volumes(work, archive, V15_ZIP, edit)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base_zip', type=Path)
    args = parser.parse_args()
    stage(args.base_zip.resolve())
