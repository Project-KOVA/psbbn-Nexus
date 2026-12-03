/* SPDX-License-Identifier: MIT */
#if NEXUS_MUSIC_REFRESH
#include "../../src/media/music_map.h"

#define MUSIC_SCRIPT "file:/opt0/bn/script/"
static int music_refresh_pid, music_refresh_status;
static int music_busy_page;
static unsigned music_poll_tick;

static void music_refresh_poll(void)
{
    int status = 0, pid;
    if (!music_refresh_pid) return;
    pid = collection_settings_syscall(4007, music_refresh_pid, (uintptr_t)&status, 1);
    if (pid == 0 || pid == -4) return;
    music_refresh_status = pid == music_refresh_pid ? status + 1 : 0;
    music_refresh_pid = 0;
}

static void music_refresh_start(void)
{
    const char *const args[] = {NXMP3_REFRESH_WORKER, "refresh", 0};
    const char *const env[] = {0};
    int pid;
    if (music_refresh_pid) return;
    music_refresh_status = 0;
    if (vmc_creation_pending()) return;
    pid = collection_settings_syscall(4002, 0, 0, 0);
    if (pid == 0) {
        collection_settings_syscall(4011, (uintptr_t)args[0], (uintptr_t)args, (uintptr_t)env);
        collection_settings_syscall(4001, 1, 0, 0);
        __builtin_trap();
    }
    if (pid > 0) music_refresh_pid = pid;
}

/* top_list's signed label-menu PadState at 0x7eec reads held/pressed.
 * It dispatches the selected DOM item at 1844 through its normal href.
 * Check the live item even if the user left with Back during the scan. */
static void music_complete_page(void *amx, const int *args)
{
    unsigned now;
    int offset, *buffer, *held, *pressed, *item;
    if (!music_busy_page || next_instruction(amx) != 0x7ef4 ||
        !find_script(amx, 2644, 64976)) return;
    now = collection_ticks();
    if (now - music_poll_tick < 12) return;
    music_poll_tick = now;
    music_refresh_poll();
    if (music_refresh_pid) return;
    held = address(amx, args[1]);
    pressed = address(amx, args[2]);
    item = address(amx, 1844);
    if (!held || !pressed || *held || *pressed || !item || !*item ||
        !begin_scratch(amx, 40, &offset, &buffer)) return;
    literal(buffer, "id");
    if (native(DOM_GET_DATA, amx, (int[]){16, *item, offset, offset + 16, 32}) &&
        entry_file(amx, offset + 16, "NEXUS-MUSIC-CHECK")) {
        *held = *pressed = CONFIRM;
        music_busy_page = 0;
    }
    end_scratch(amx, offset);
}

static int music_refresh_xml(void *amx, const int *args, int *result)
{
    int start, offset, *buffer;
    const char *page;
    if (args[0] != 16 || args[4] || next_instruction(amx) != 0xe004 || !find_script(amx, 2644, 64976))
        return 0;
    music_busy_page = 0;
    music_refresh_poll();
    if (entry_file(amx, args[1], MUSIC_SCRIPT "music/music.xml")) {
        if (!music_refresh_pid && !vmc_creation_pending() &&
            collection_settings_syscall(4033, (uintptr_t)NXMP3_REFRESH_PENDING, 0, 0) == 0)
            guest_call(0x911ba0, NXMP3_REFRESH_WORKER " recover", 0, 0, 0);
        return 0;
    }
    start = entry_file(amx, args[1], MUSIC_SCRIPT "nexus-music-refresh.xml");
    if (!start && !entry_file(amx, args[1], MUSIC_SCRIPT "nexus-music-check.xml")) return 0;
    if (!begin_scratch(amx, 64, &offset, &buffer)) return 0;
    if (start) music_refresh_start();
    if (music_refresh_pid) {
        page = MUSIC_SCRIPT "nexus-music-refresh.xml";
        music_busy_page = 1;
        music_poll_tick = collection_ticks();
    }
    else if (music_refresh_status == 1) page = MUSIC_SCRIPT "nexus-music-status.xml";
    else if (music_refresh_status == (3 << 8) + 1) page = MUSIC_SCRIPT "nexus-music-complete.xml";
    else page = MUSIC_SCRIPT "nexus-music-error.xml";
    literal(buffer, page);
    *result = native(XML_LOAD_START, amx, (int[]){16, offset, args[2], args[3], args[4]});
    end_scratch(amx, offset);
    return 1;
}
#endif
