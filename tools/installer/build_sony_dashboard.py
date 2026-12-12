"""Build the RC8 dashboard and launcher from extracted Sony Splash Handoff v01 inputs."""
import argparse
from pathlib import Path

import dashboard_photo_payload
import dashboard_script_cache_payload
import dashboard_sine_table
import dashboard_startup_payload
from dashboard_startup_launcher import launcher
from dashboard_startup_payload import sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dashboard', type=Path)
    parser.add_argument('control', type=Path, help='verified English reference executable')
    parser.add_argument('launcher', type=Path)
    parser.add_argument('output', type=Path, help='new directory for compiled components')
    args = parser.parse_args()
    original = args.dashboard.read_bytes()
    control = args.control.read_bytes()
    rc = launcher(args.launcher.read_bytes())
    args.output.mkdir(parents=True, exist_ok=False)
    startup = args.output / 'startup'
    dashboard_startup_payload.build(original, control, startup)
    sine, _ = dashboard_sine_table.build((startup / 'bn').read_bytes(), control)
    photo, _ = dashboard_photo_payload.build(sine, control, args.output / 'photo')
    dashboard, _ = dashboard_script_cache_payload.build(photo, control, args.output / 'scripts')
    if sha(dashboard) != '9dc232dd4bc58809c6afa7e74a1acf4c483c0dccc5521665640e938802ca0f92':
        raise ValueError('Compiled dashboard differs from the reviewed RC8 build')
    if sha(rc) != '3a90f4e9ce051e8c9f0f6f7139d6cbf368035743725e29f9092469c4bfeb899f':
        raise ValueError('Launcher differs from the reviewed RC8 build')
    (args.output / 'bn').write_bytes(dashboard)
    (args.output / 'rc.bn').write_bytes(rc)
    print(f'Dashboard {sha(dashboard)}\nLauncher {sha(rc)}')


if __name__ == '__main__':
    main()
