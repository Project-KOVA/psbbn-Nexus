"""Build MMCE dashboard workers with the existing private Nexus toolchain inputs."""
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
IMAGE = 'psbbn-nexus-open-bn-env:v01'


def build(main, catalogs_only=False, music_recovery=False):
    work = ROOT / 'build' / ('live-library-music-recovery-4g' if music_recovery else 'card-test-v01')
    (ROOT / 'private').mkdir(exist_ok=True)  # mountpoint beneath the read-only checkout
    shared = main / 'build'
    work.mkdir(parents=True, exist_ok=True)

    def run(name, script, args=(), env=(), overlay=()):
        output = work / name
        output.mkdir(exist_ok=True)
        cmd = ['docker', 'run', '--rm', '--pull', 'never', '--network', 'none', '--cpus', '2',
               '--tmpfs', '/build', '--mount', 'type=volume,source=nexus-open-bn-v01,target=/work,readonly']
        for source, target, readonly in [(ROOT, '/nexus', True), (shared, '/nexus/build', True),
                (main / 'private', '/nexus/private', True), (output, '/out', False), *overlay]:
            cmd += ['--mount', f'type=bind,source={source},target={target}' + (',readonly' if readonly else '')]
        for item in env:
            cmd += ['--env', item]
        subprocess.run([*cmd, IMAGE, 'python3', '-B', script, *args], check=True)

    def music():
        output = work / 'music'
        output.mkdir(exist_ok=True)
        shutil.copytree(shared / 'music-refresh-v01/target-worker/sqlite2', output / 'sqlite2', dirs_exist_ok=True)
        run('music', '/nexus/tools/discovery/library_worker_container.py', env=['NX_MUSIC_WORKER=1'])
        player = work / 'player'
        player.mkdir(exist_ok=True)
        for name in ['gateways.S', 'payload.ld']:
            shutil.copyfile(shared / 'music-refresh-v01' / name, player / name)
        run('player', '/nexus/tools/media/build_container.py')
        run('player', '/nexus/tools/media/patch_player.py', ['music-refresh-v01'],
            overlay=[(player, '/nexus/build/music-refresh-v01', False)])

    if music_recovery:
        music()
        return

    run('apps', '/nexus/tools/discovery/library_worker_container.py', env=['NX_APPS_WORKER=1'])
    jackets = work / 'jackets'
    jackets.mkdir(exist_ok=True)
    for name in ['libz.so.1', 'input-contract.json', 'nexus_abi_numbers.h']:
        shutil.copyfile(shared / 'jackets-v01/native' / name, jackets / name)
    run('jackets', '/nexus/tools/discovery/guest_container.py', env=['NEXUS_DISCOVERY_VERSION=jackets-v01'])
    ps1 = work / 'ps1'
    ps1.mkdir(exist_ok=True)
    candidate = shared / 'ps1-auto-sets-v06/runtime'
    shutil.copytree(candidate / 'worker/sqlite2', ps1 / 'sqlite2', dirs_exist_ok=True)
    run('ps1', '/nexus/tools/ps1/build_library_worker.py', ['--container'],
        overlay=[(candidate, '/candidate', True), (ps1, '/candidate/worker', False)])
    if catalogs_only:
        return
    output = work / 'library'
    output.mkdir(exist_ok=True)
    shutil.copytree(shared / 'music-refresh-v01/target-worker/sqlite2', output / 'sqlite2', dirs_exist_ok=True)
    run('library', '/nexus/tools/discovery/library_worker_container.py')
    run('reader', '/nexus/tools/vmc/worker_container.py')
    creator = work / 'creator'
    creator.mkdir(exist_ok=True)
    baseline = shared / 'vmc-fixed-browse-v01/worker'
    for name in ['input-pins', 'host-check.log']:
        shutil.copyfile(baseline / name, creator / name)
    shutil.copytree(baseline / 'include', creator / 'include', dirs_exist_ok=True)
    run('creator', '/nexus/tools/vmc/build_create_card.py', ['--container', '--console'])
    music()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('main', type=Path, help='Nexus development checkout containing pinned build inputs')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--catalogs-only', action='store_true')
    mode.add_argument('--music-recovery', action='store_true', help='Build only the Music payloads for the v15 successor')
    options = parser.parse_args()
    build(options.main.resolve(), options.catalogs_only, options.music_recovery)
