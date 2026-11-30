#!/bin/bash
# SPDX-License-Identifier: MIT
# Invoked in its own session after rc.bn observes the dashboard's clean exit.
export PATH=/sbin:/bin:/usr/sbin:/usr/bin

fail() {
    message="Nexus shutdown stopped: $1. The console remains powered."
    printf '%s\n' "$message" >&2
    printf '%s\n' "$message" >/dev/console
    exit 1
}

[ "$EUID" = 0 ] && [ -r /proc/mounts ] && [ -r /proc/swaps ] || fail 'system preflight'
cd / || fail 'root directory'

# The dashboard has drained its settings child and completed its own cleanup.
# Use the stock SysV helper to stop the remaining services outside this session.
/sbin/killall5 -15 || fail 'stopping services'
/bin/sleep 1
/sbin/killall5 -9 || fail 'stopping remaining services'
/bin/sync || fail 'filesystem sync'

{
    read -r header || fail 'swap status unavailable'
    if read -r swap; then /sbin/swapoff -a || fail 'disabling swap'; fi
} </proc/swaps
{
    read -r header || fail 'swap status unavailable'
    if read -r swap; then fail 'swap still active'; fi
} </proc/swaps

for target in /mnt/mc00 /mnt/mc10 /opt2 /net /bntmp /channels /opt0 /opt1; do
    if /bin/grep -q "^[^ ]* $target " /proc/mounts; then
        /bin/umount -n "$target" || /bin/mount -n -o remount,ro "$target" || fail "$target still writable"
    fi
done
/bin/mount -n -o remount,ro / || fail 'root filesystem still writable'
root_ro=0
while read -r device target filesystem options rest; do
    case $filesystem in proc|devpts|usbdevfs) continue ;; esac
    case ",$options," in
        *,ro,*) [ "$target" != / ] || root_ro=1 ;;
        *) fail "$target still writable" ;;
    esac
done </proc/mounts
[ "$root_ro" = 1 ] || fail 'root mount status unavailable'

/bin/sync || fail 'final filesystem sync'
/sbin/nexus-hdd-flush || fail 'internal HDD cache flush'
/sbin/halt -f -n -d -p
fail 'Linux power-off returned'
