"""Prepare the Sony shutdown launcher from an extracted rc.bn file."""
import argparse
import hashlib
from pathlib import Path


RC_SHA = 'c4d9a4ed7315c04fcceb3bb0fa8408538e85cf78413eb38c96827fb6153dd729'
OLD_LAUNCH = (b'/bin/su -l root -s /bin/sh -c "cd /opt0/bn ; ./bn >/tmp/bn.log 2>&1; '
              b'if [ \\$? -eq 86 ]; then cd /; exec /usr/bin/setsid /etc/rc.d/nexus-poweroff; fi"')
NEW_LAUNCH = (b"s=$(/bin/su -l root -s /bin/sh -c 'cd /opt0/bn; ./bn >/tmp/bn.log 2>&1; echo $?')\n"
              b'[ "$s" = 86 ] && (cd /; /usr/bin/setsid /etc/rc.d/nexus-poweroff) &')


def update_launcher(original):
    if hashlib.sha256(original).hexdigest() != RC_SHA or original.count(OLD_LAUNCH) != 1:
        raise ValueError('Expected the original Sony PS1 Sets launcher')
    updated = original.replace(OLD_LAUNCH, NEW_LAUNCH)
    if len(updated) != len(original):
        raise ValueError('The launcher must fit its existing allocation')
    return updated


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    updated = update_launcher(args.source.read_bytes())
    with args.destination.open('xb') as output:
        output.write(updated)


if __name__ == '__main__':
    main()
