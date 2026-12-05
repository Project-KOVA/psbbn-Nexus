"""Build and sign a v3 release from a finished system image and reviewed upgrade history."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

import prepare_private_test_image as stage
from prepare_lba48_package import write_json

TOOLS = Path(__file__).resolve().parent
SESSION = '/home/bn/.xsession'
NET = 5372903424
METADATA_PIN = 'ab9139d54a12f7fee41cdf7b87f7e2a9222d7de36cc4396f9c07f3622882bded'
RUNTIMES = ('PP.NEXUS.RUNTIME', 'PP.NEXUS.PSX')


def runtime_policy(image, disk, history):
    layout = stage.headers(image)
    rules = []
    for name in RUNTIMES:
        rows = [row for row in layout if row['name'] == name]
        if len(rows) != 1:
            raise ValueError('Expected one runtime partition named ' + name)
        row = rows[0]
        offset, size = row['start'] * 512, row['length'] * 512
        if (size != stage.RUNTIME_BYTES or offset % size or offset < stage.RUNTIME_OFFSET or
                row['kind'] != 0x100 or row['flags'] or any(row['raw'][76:80])):
            raise ValueError('Unsupported runtime partition geometry for ' + name)
        target = stage.digest(disk, offset + 1024, size - 1024)
        # An explicit null is reviewed evidence that a predecessor had no partition.
        known = {pin for state in history for pin in state.get('nativeRuntimes', {}).get(name, [])}
        rules.append(dict(name=name, sha256=target, allowMissing=None in known,
                          previousSha256=sorted(known - {target, None})))
    return rules

def publish(folder, policy_path, history_paths):
    local = stage.load(folder/'installer-package.json')
    policy = stage.load(policy_path)
    profile = policy['profile']
    if local['requiredProfile'] != profile:
        raise ValueError('Image and release policy hardware profiles differ')
    history = [item for path in history_paths for item in stage.load(path) if item['profile'] == profile]
    image = Path(local['system']['file']).resolve(strict=True)
    fresh = folder/'exfat-metadata.bin'
    if image.parent != folder or image.stat().st_size != stage.SYSTEM_BYTES:
        raise ValueError('Expected the finished 7 GiB system image in the selected package')
    if fresh.stat().st_size != 20578304 or hashlib.sha256(fresh.read_bytes()).hexdigest() != METADATA_PIN:
        raise ValueError('Unexpected exFAT template')
    components = []
    runtimes = []
    with image.open('rb') as disk:
        full, body = hashlib.sha256(), hashlib.sha256()
        for i, block in enumerate(stage.blocks(disk,0,stage.SYSTEM_BYTES)):
            full.update(block)
            body.update(block if i else block[1024:])
        if (full.hexdigest(), body.hexdigest()) != (local['system']['sha256'],local['system']['bodySha256']):
            raise ValueError('System image differs from its build record')
        volumes = {at:stage.Ext2Reader(disk,at,stage.EXT2_BYTES) for at in (NET,stage.ROOT_OFFSET,stage.DASHBOARD_OFFSET)}
        for path, action in sorted(policy['actions'].items()):
            at = NET if path == SESSION else stage.ROOT_OFFSET if path.startswith('/etc/') else stage.DASHBOARD_OFFSET
            fs = volumes[at]
            node = fs.lookup(path)
            if node['mode'] & 0xf000 != 0x8000:
                raise ValueError('Expected regular file '+path)
            sha = stage.sha(fs.contents(node))
            item = dict(path=path, action=action, permissions=node['mode'] & 0o7777, sha256=sha)
            if action == 'guarded':
                known = {pin for state in history for pin in state['guarded'].get(path, [])}
                item['previousSha256'] = sorted(known - {sha})
            components.append(item)
        if policy.get('nativeRuntimes') is True:
            runtimes = runtime_policy(image, disk, history)
    # The two unmarked RC7 profiles share a dashboard digest. Only offer the
    # RC7 predecessors when the updater also checks their shared runtime hashes.
    legacy_dashboards = sorted({digest for state in history if runtimes or 'nativeRuntimes' not in state
                                for digest in state['legacyDashboards']})
    doc = dict(format='nexus-hdd-package',version=3,release=local['system']['label'],
               system=dict(name=image.name,bytes=image.stat().st_size,sha256=full.hexdigest(),bodySha256=body.hexdigest()),
               fresh=dict(name=fresh.name,bytes=fresh.stat().st_size,sha256=METADATA_PIN,diskBytes=160041885696),
               operations=dict(fresh=['hybrid-fresh-v1'],update=['ext2-files-v1']),
               required=dict(profile=profile,legacyDashboards=legacy_dashboards,components=components))
    # The history record travels with the publisher's release inputs. Include transitive
    # predecessors so a later release can support skipped versions without hand-typing hashes.
    record = dict(profile=profile,release=doc['release'],systemSha256=full.hexdigest(),legacyDashboards=doc['required']['legacyDashboards'],
                  guarded={c['path']:sorted({c['sha256'],*c['previousSha256']}) for c in components if c['action']=='guarded'})
    if runtimes:
        doc['operations']['update'].append('apa-runtimes-v1')
        doc['required']['nativeRuntimes'] = runtimes
        record['nativeRuntimes'] = {r['name']: [r['sha256'], *r['previousSha256'], *([None] if r['allowMissing'] else [])]
                                    for r in runtimes}
    names = ['release-history.json','nexus-package.sig','nexus-package.json']
    if any((folder/name).exists() for name in names):
        raise FileExistsError('Publish each release into a new package folder')
    with TemporaryDirectory(dir=folder) as tmp:
        staging = Path(tmp)
        manifest = staging/names[-1]
        write_json(manifest,doc)
        write_json(staging/names[0],[record])
        ps = ['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File']
        subprocess.run([*ps,TOOLS/'Sign-NexusManifest.ps1','-Manifest',manifest],check=True)
        pin = stage.sha(manifest.read_bytes())
        result = subprocess.check_output([*ps,TOOLS/'Test-NexusRelease.ps1','-ManifestPath',manifest,'-ExpectedSha256',pin])
        modes = json.loads(result.decode('utf-8-sig'))
        if any(modes.values()):
            raise ValueError(modes)
        for name in names:
            (staging/name).rename(folder/name)
    print(doc['release'], full.hexdigest(), pin)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--policy',type=Path,required=True)
    parser.add_argument('--history',type=Path,action='append',default=[],help='Additional reviewed predecessor records for this release')
    args = parser.parse_args()
    publish(args.folder.resolve(strict=True),args.policy,[TOOLS/'release-history.json',*args.history])
