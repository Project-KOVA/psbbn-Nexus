"""Run the exact shutdown sequence with synthetic mounts and fake commands."""

import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


SOURCE = Path(__file__).resolve().parents[1] / 'src/shutdown/nexus-poweroff.sh'
COMMANDS = ('/sbin/killall5', '/bin/sleep', '/bin/sync', '/sbin/swapoff', '/bin/umount',
            '/bin/mount', '/sbin/nexus-hdd-flush', '/sbin/halt')
STUBS = r'''
fake_killall5() { echo "stop $1"; }
fake_sleep() { :; }
fake_sync() { echo sync; }
fake_swapoff() {
    echo swapoff
    if [ "$scenario" != swap_busy ]; then sed -i '2,$d' "$fixture/swaps"; fi
}
fake_umount() { echo "unmount $2"; return 1; }
fake_mount() {
    echo "readonly $4"
    if [ "$scenario" = busy ] && [ "$4" = /channels ]; then return 1; fi
    sed -i "s| $4 ext2 rw | $4 ext2 ro |" "$fixture/mounts"
}
fake_nexus_hdd_flush() { echo flush; [ "$scenario" != flush_error ]; }
fake_halt() { echo "halt $*"; exit 0; }
'''


def run(scenario):
    # Replace every command capable of changing system state before invoking Bash.
    mapping = {command: 'fake_' + command.rsplit('/', 1)[1].replace('-', '_') for command in COMMANDS}
    mapping.update({'/proc/mounts': '"$fixture/mounts"', '/proc/swaps': '"$fixture/swaps"',
                    '/dev/console': '"$fixture/console"', '$EUID': '$mock_uid'})
    pattern = re.compile('|'.join(re.escape(value) for value in mapping))
    script = STUBS + pattern.sub(lambda match: mapping[match[0]], SOURCE.read_text(encoding='utf-8'))
    assert all(command not in script for command in COMMANDS)

    with TemporaryDirectory() as scratch:
        fixture = Path(scratch)
        mounts = ['/dev/hda1 / ext2 rw 0 0', '/dev/hda9 /channels ext2 rw 0 0', 'none /proc proc rw 0 0']
        if scenario == 'extra_mount':
            mounts.append('/dev/extra /other ext2 rw 0 0')
        (fixture / 'mounts').write_text('\n'.join(mounts) + '\n')
        (fixture / 'swaps').write_text('Filename Type Size Used Priority\n/dev/hda2 partition 32 0 -1\n')
        return subprocess.run(['bash', '-c', script], capture_output=True, text=True, check=False,
                              env={**os.environ, 'fixture': scratch, 'scenario': scenario,
                                   'mock_uid': '500' if scenario == 'unprivileged' else '0'})


def main():
    clean = run('clean')
    assert clean.returncode == 0, clean.stderr
    assert clean.stdout.splitlines() == ['stop -15', 'stop -9', 'sync', 'swapoff', 'unmount /channels',
                                          'readonly /channels', 'readonly /', 'sync', 'flush', 'halt -f -n -d -p']
    for scenario, reason in (('unprivileged', 'system preflight'), ('swap_busy', 'swap still active'),
                             ('busy', '/channels still writable'), ('extra_mount', '/other still writable'),
                             ('flush_error', 'internal HDD cache flush')):
        failed = run(scenario)
        assert failed.returncode == 1 and reason in failed.stderr and 'halt' not in failed.stdout, failed
    print('Shutdown backend ordering, read-only fallback and five failure guards passed.')


if __name__ == '__main__':
    main()
