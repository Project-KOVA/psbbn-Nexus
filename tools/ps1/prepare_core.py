"""Export exact PsxCore inputs into Nexus; never modify reference projects."""
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT/'build/psxcore-launch-v01'
PIN = '5d4de02f57933f70c48335d938c1d4c8b69634ad'
IMAGE = 'sha256:e390699d46818e7c736f414ae5b1789d3ef7d3d914ce646a8a7bd027bd7e4521'
DRIVERS = {
    'usbd.irx.usbexfat': '5ea4818ba1cf5207f6d7cadb4c13b5afa88c37c260750c21155b079a8c18f369',
    'usbhdfsd.irx.usbexfat': '70a369e47745e7f995fa771edbbfed086727b759fba915a7070c0fbcf061dd34',
    'usbd.irx.ata': '4e1d39365854747117a08f8a8d843937614590ea072cf2b70f6e4c2ebbf3c6ee',
    'usbhdfsd.irx.ata': '1cc865cd09997bd708e9e102c0f0f1f17f352b7844b282fcfa6a00f38609db9c',
}


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def main():
    repo = ROOT.parent/'LUNA/psxcore'
    raw = subprocess.check_output(['git', '-c', 'safe.directory='+repo.as_posix(),
                                   '-C', str(repo), 'archive', PIN])
    OUT.mkdir(exist_ok=False)
    tree = OUT/'psxcore'
    manifest = {}
    with tarfile.open(fileobj=io.BytesIO(raw)) as archive:
        for member in archive:
            if member.isdir():
                continue
            name = PurePosixPath(member.name)
            assert member.isfile() and not name.is_absolute() and '..' not in name.parts
            p = tree/member.name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(archive.extractfile(member).read())
            manifest[member.name] = digest(p)
    drivers = ROOT.parent/'LUNA/nhddl/build-psxcore/psxcore-drivers'
    (OUT/'drivers').mkdir()
    for name, expected in DRIVERS.items():
        assert digest(drivers/name) == expected, name
        shutil.copyfile(drivers/name, OUT/'drivers'/name)
    report = dict(revision=PIN, git_archive_sha256=hashlib.sha256(raw).hexdigest(),
        build_image=IMAGE, sources=manifest, driver_sha256=DRIVERS,
        driver_upstream_revision='2bd309688537eff30fe8b218f7ec4d615f7b9824',
        igr_enabled=False, disc_swap_enabled=False, reference_written=False)
    (OUT/'inputs.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f'Exported {len(manifest)} exact PsxCore files and four checked modules.')


if __name__ == '__main__':
    main()
