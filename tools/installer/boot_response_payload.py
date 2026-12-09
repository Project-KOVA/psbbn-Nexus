"""Overlap Music recovery with the native Nexus MMCE splash wait."""

from music_refresh_payload import BOOT_ANCHOR, boot_launcher

SPLASH_WAIT = b'/etc/rc.d/psbbn-splash wait || exit 1\n'
WAIT_START = b'boot_mark splash_wait_start\n'
WAIT_DONE = b'boot_mark splash_wait_done\n'
MUSIC_START_MARK = b'    boot_mark music_catalog_start\n'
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
wait_for_music() {
    if [ -n "$music_pid" ]; then
        wait "$music_pid" || :
    fi
}
'''


def boot_response_launcher(launcher):
    music = boot_launcher(BOOT_ANCHOR)
    traced_wait = WAIT_START + SPLASH_WAIT + WAIT_DONE
    wait = traced_wait if traced_wait in launcher else SPLASH_WAIT
    if wait == traced_wait:
        anchor = b'if [ -x /opt0/bn/nexus/music-refresh ]; then\n'
        music = music.replace(anchor, anchor + MUSIC_START_MARK, 1)
    if launcher.count(wait) != 1 or launcher.count(music) != 1:
        raise ValueError('Unexpected Nexus MMCE boot launcher')
    # Let a recovery already in progress finish even on a splash failure.
    # The native wait still decides whether the dashboard may start.
    handoff = (MUSIC_START + WAIT_START +
               b'if ! /etc/rc.d/psbbn-splash wait; then\n'
               b'    wait_for_music\n'
               b'    exit 1\n'
               b'fi\n' + WAIT_DONE)
    return launcher.replace(wait, handoff, 1).replace(music, b'wait_for_music\n' + BOOT_ANCHOR, 1)
