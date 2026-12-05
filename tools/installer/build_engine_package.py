"""Wrap a verified dual-mode image package with a signed, supplied Orbit engine."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess


def sha(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


def build(folder, resources, version, entry, separate_languages=False):
    folder = folder.resolve(strict=True)
    manifest = json.loads((folder / 'nexus-package.json').read_text(encoding='utf-8-sig'))
    index = folder / 'languages/index.json'
    if separate_languages and ((folder / 'languages').exists() or entry != 'Invoke-Nexus-LanguageEngine.ps1'):
        raise ValueError('A separate-pack image requires the language engine and a base folder without language files')
    if not all(manifest.get('operations', {}).get(mode) for mode in ('fresh', 'update')):
        raise ValueError('The same image must declare both Fresh Install and Update only')
    system = folder / manifest['system']['name']
    if system.stat().st_size != manifest['system']['bytes'] or sha(system) != manifest['system']['sha256']:
        raise ValueError('System image differs from the inner package')
    engine = folder / 'engine'
    engine.mkdir(exist_ok=False)
    for source in resources.iterdir():
        if source.is_file() and (source.suffix in ('.ps1', '.cs', '.xml') or source.name == 'LICENSE'):
            shutil.copyfile(source, engine / source.name)
    if not (engine / entry).is_file():
        raise ValueError('Missing package engine entry')
    files = []
    for source in sorted(folder.rglob('*')):
        if source.is_symlink():
            raise ValueError('Engine package cannot contain links')
        if source.is_file():
            name = source.relative_to(folder).as_posix()
            if name in ('nexus-engine.json', 'nexus-engine.sig'):
                raise ValueError('Publish into a new engine package')
            files.append(dict(name=name, bytes=source.stat().st_size, sha256=sha(source)))
    if len(files) > 128:
        raise ValueError('Engine package exceeds the interface file limit')
    doc = dict(format='nexus-engine-package', version=1, release=manifest['release'], profile=manifest['required']['profile'],
               modes=dict(fresh=True, update=True), system=dict(name=system.name),
               fresh=dict(name=manifest['fresh']['name'], diskBytes=manifest['fresh']['diskBytes']),
               reservationBytes=8623489024, packageManifest='nexus-package.json',
               engine=dict(interface=1, version=version, platform='win32', arch='x64', entry='engine/' + entry), files=files)
    if separate_languages:
        doc['options'] = dict(languagePack=1)
    elif index.exists():
        doc['options'] = dict(languages=json.loads(index.read_text(encoding='utf-8-sig'))['languages'])
    envelope = folder / 'nexus-engine.json'
    envelope.write_text(json.dumps(doc, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    subprocess.run(['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                    str(Path(__file__).with_name('Sign-NexusManifest.ps1')), '-Manifest', str(envelope)], check=True)
    print(json.dumps(dict(envelopeSha256=sha(envelope), files=len(files), engine=version,
                          imageSha256=manifest['system']['sha256']), indent=2))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--resources', type=Path, required=True)
    parser.add_argument('--engine-version', required=True)
    parser.add_argument('--entry', default='Run-Nexus-Gui-Job.ps1')
    parser.add_argument('--separate-language-packs', action='store_true')
    args = parser.parse_args()
    build(args.folder, args.resources, args.engine_version, args.entry, args.separate_language_packs)
