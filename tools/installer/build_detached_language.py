"""Sign one separately downloadable language overlay for a Nexus image."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile

PAYLOADS = ('nexus-package.json', 'nexus-package.sig', 'changed-blocks.nxj', 'changed-blocks.nxj.sha256')


def read_json(file):
    return json.loads(file.read_text(encoding='utf-8-sig'))


def build(base, variant, output):
    original = read_json(base / 'nexus-package.json')
    localized = read_json(variant / 'nexus-package.json')
    provenance = read_json(variant / 'provenance.json')
    if original['required']['profile'] != localized['required']['profile'] or original['fresh'] != localized['fresh']:
        raise ValueError('The language variant differs from the base profile or layout')
    if (original['system']['name'], original['system']['bytes']) != (localized['system']['name'], localized['system']['bytes']):
        raise ValueError('The language variant does not target the base image')
    if output.suffix != '.nexus-lang':
        raise ValueError('Use the .nexus-lang extension')
    payloads = {name: (variant / name).read_bytes() for name in PAYLOADS}
    limits = (65536, 384, 24 * 1024**2, 128)
    if any(len(data) > limit for data, limit in zip(payloads.values(), limits)) or len(payloads['nexus-package.sig']) != 384:
        raise ValueError('Language overlay exceeds its supported size')
    if hashlib.sha256(payloads['changed-blocks.nxj']).hexdigest() != payloads['changed-blocks.nxj.sha256'].decode('ascii').strip():
        raise ValueError('Language overlay journal differs from its checksum')
    doc = dict(format='nexus-language-pack', version=1, label=provenance['label'], language=provenance['code'],
               profile=original['required']['profile'], baseImageSha256=original['system']['sha256'],
               upstream={key: provenance[key] for key in ('url', 'version', 'sha256')},
               files=[dict(name=name, bytes=len(data), sha256=hashlib.sha256(data).hexdigest()) for name, data in payloads.items()])
    raw = json.dumps(doc, ensure_ascii=False, indent=2).encode('utf-8')
    if len(raw) > 8192 or not 1 <= len(doc['label']) <= 80:
        raise ValueError('Language pack metadata is too large')
    with TemporaryDirectory() as temp:
        manifest = Path(temp) / 'language.json'
        manifest.write_bytes(raw)
        subprocess.run(['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                        str(Path(__file__).with_name('Sign-NexusManifest.ps1')), '-Manifest', str(manifest)], check=True)
        signature = manifest.with_suffix('.sig').read_bytes()
    with ZipFile(output, 'x', ZIP_DEFLATED) as archive:
        archive.writestr('language.json', raw, ZIP_STORED)
        archive.writestr('language.sig', signature, ZIP_STORED)
        for name, data in payloads.items():
            archive.writestr(name, data)
    print(f'{output.name} {output.stat().st_size:,} bytes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('variant', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    build(args.base, args.variant, args.output)
