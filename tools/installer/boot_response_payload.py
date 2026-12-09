"""Prepare an instrumented third-party RC8 dashboard launcher."""

from music_refresh_payload import BOOT_ANCHOR

MARK = b'''boot_mark() {
    read -r uptime idle </proc/uptime && echo "$uptime $1" >>/var/run/nexus-boot-timing
}
: >/var/run/nexus-boot-timing
'''
SIGNAL = b'/bin/kill -ALRM `/bin/cat /var/run/bn_asap.pid`\n'
SPLASH_WAIT = b'''loop=0
while true; do
\tif [ $loop -eq 30 ]; then
\t\t/usr/bin/killall -9 bn_asap
\t\t/bin/usleep 2000000
\t\t/bin/rm -f /var/run/bn_asap.pid
\t\tbreak
\tfi
\t/sbin/pidof bn_asap > /dev/null 2>&1
\tif [ $? -eq 0 ]; then
\t\t/bin/usleep 100000
\t\tloop=$(($loop+1))
\telse
\t\tbreak
\tfi
done
'''
MUSIC = b'''if [ -x /opt0/bn/nexus/music-refresh ]; then
    if /opt0/bn/nexus/music-refresh boot >/tmp/nexus-music-recovery.log 2>&1; then
        boot_mark music_catalog_ready
    else
        boot_mark music_catalog_unavailable
    fi
fi
'''
SPLASH_PID = b'''splash_pid=
read -r splash_pid 2>/dev/null </var/run/bn_asap.pid
case "$splash_pid" in
    ''|*[!0-9]*|0|1) splash_pid= ;;
esac
splash_alive() {
    if [ -n "$splash_pid" ]; then
        if read -r pid comm state rest 2>/dev/null <"/proc/$splash_pid/stat" &&
           [ "$pid" = "$splash_pid" ] && [ "$comm" = '(bn_asap)' ] &&
           [ "$state" != Z ]; then
            return 0
        fi
        splash_pid=
    fi
    /sbin/pidof bn_asap >/dev/null 2>&1
}
'''
READY_WAIT = b'''boot_mark splash_wait
loop=0
while splash_alive; do
    if [ "$loop" -eq 60 ]; then
        boot_mark splash_timeout
        /usr/bin/killall -9 bn_asap
        /bin/usleep 2000000
        /bin/rm -f /var/run/bn_asap.pid
        break
    fi
    /bin/usleep 50000
    loop=$((loop+1))
done
boot_mark splash_handoff
'''
MUSIC_START = b'''music_pid=
if [ -x /opt0/bn/nexus/music-refresh ]; then
    (
        boot_mark music_catalog_start
        if /opt0/bn/nexus/music-refresh boot >/tmp/nexus-music-recovery.log 2>&1; then
            boot_mark music_catalog_ready
        else
            boot_mark music_catalog_unavailable
        fi
    ) &
    music_pid=$!
fi
'''
MUSIC_WAIT = b'''if [ -n "$music_pid" ]; then
    wait "$music_pid"
fi
'''


def boot_response_launcher(launcher, *, trace_only=False):
    def replace(old, new):
        nonlocal launcher
        if launcher.count(old) != 1:
            raise ValueError('Unexpected third-party RC8 boot launcher')
        launcher = launcher.replace(old, new, 1)

    # Initialize the same trace earlier so it includes the original signal.
    replace(MARK, b'')
    replace(SIGNAL, MARK + (b'' if trace_only else SPLASH_PID) +
            b'boot_mark splash_signal\n' + SIGNAL)
    if trace_only:
        replace(SPLASH_WAIT, b'boot_mark splash_wait\n' + SPLASH_WAIT.replace(
            b'\t\t/usr/bin/killall', b'\t\tboot_mark splash_timeout\n\t\t/usr/bin/killall') +
            b'boot_mark splash_handoff\n')
        replace(MUSIC, MUSIC.replace(b'    if /opt0', b'    boot_mark music_catalog_start\n    if /opt0'))
    else:
        replace(SPLASH_WAIT, MUSIC_START + READY_WAIT)
        replace(MUSIC + BOOT_ANCHOR, MUSIC_WAIT + BOOT_ANCHOR)
    return launcher
