/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * One-time HDD boot setting only. No HDD driver or disk-writing API is used.
 * Configuration access follows the pinned OSDMenu installer's CD/DVD API.
 */
#include <debug.h>
#include <iopcontrol.h>
#include <kernel.h>
#include <libcdvd.h>
#include <libpad.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct boot_setup_status {
    uint32_t magic, version, phase, error, enabled, writes_attempted;
    uint8_t before[15], after[15];
};
volatile struct boot_setup_status nexus_boot_setup_status = {0x4e584253, 1, 0, 0, 0, 0, {0}, {0}};
static unsigned char pad_buffer[256] __attribute__((aligned(64)));

static void pause_poll(void) {
    unsigned i;
    for (i = 0; i < 200000; i++) __asm__ volatile("nop");
}

/* Retry bounds do not bound a lower-level synchronous RPC which never returns. */
static int config_transfer(int write, uint8_t data[15]) {
    unsigned i;
    u32 result = 0xffffffff;
    int ret = 0, ok = 0;
    for (i = 0; i < 128; i++) {
        ret = sceCdOpenConfig(0, write ? 1 : 0, 1, &result);
        if (ret && !(result & 9)) break;
        pause_poll();
    }
    if (!ret || result) return -1;
    for (i = 0; i < 128; i++) {
        ret = write ? sceCdWriteConfig(data, &result) : sceCdReadConfig(data, &result);
        if (ret && !(result & 9)) break;
        pause_poll();
    }
    ok = ret && result == 0;
    for (i = 0; i < 128; i++) {
        ret = sceCdCloseConfig(&result);
        if (ret && !(result & 9)) break;
        pause_poll();
    }
    return ok && ret && result == 0 ? 0 : -2;
}

static int stop_error(unsigned code, const char *message) {
    nexus_boot_setup_status.error = code;
    nexus_boot_setup_status.phase = 9;
    scr_printf("\nStopped: %s\nNo automatic retry or rollback.\n", message);
    SleepThread();
    return 1;
}

int main(void) {
    uint8_t before[15], fresh[15], desired[15], after[15];
    struct padButtonStatus buttons;
    sceSifInitRpc(0);
    while (!SifIopReset("", 0)) {}
    while (!SifIopSync()) {}
    sceSifInitRpc(0);
    init_scr();
    nexus_boot_setup_status.phase = 1;
    scr_printf("PSBBN-Nexus HDD Boot Setup\n\n");
    scr_printf("Checks one console boot setting. Does not format or write the HDD.\n");
    if (!sceCdInit(SCECdINoD) || config_transfer(0, before))
        return stop_error(1, "could not read the current console setting");
#ifdef NEXUS_SETUP_TEST_SEED
    /* Separate emulator harness builds only. Never included in the user ELF. */
    before[0] = NEXUS_SETUP_TEST_SEED;
    if (config_transfer(1, before) || config_transfer(0, before))
        return stop_error(8, "virtual test seed failed");
#endif
    memcpy((void *)nexus_boot_setup_status.before, before, sizeof(before));
    nexus_boot_setup_status.enabled = (before[0] & 3) == 2;
    nexus_boot_setup_status.phase = 2;
    if (nexus_boot_setup_status.enabled) {
        memcpy((void *)nexus_boot_setup_status.after, before, sizeof(before));
        nexus_boot_setup_status.phase = 6;
        scr_printf("\nHDD boot is already enabled. No setting was written.\n");
        scr_printf("You can turn the console off.\n");
        SleepThread();
        return 0;
    }
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    if (padInit(0) != 1 || !padPortOpen(0, 0, pad_buffer))
        return stop_error(2, "controller is unavailable; setting unchanged");
    scr_printf("\nHDD boot is disabled.\nX: enable HDD boot once. Circle: leave unchanged.\n");
    nexus_boot_setup_status.phase = 3;
    for (;;) {
        int state = padGetState(0, 0);
        if ((state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) && padRead(0, 0, &buttons)) {
            unsigned pressed = (unsigned)(0xffff ^ buttons.btns);
            if (pressed & PAD_CIRCLE) {
                if (config_transfer(0, after) || memcmp(before, after, sizeof(after)))
                    return stop_error(6, "cancelled setting could not be verified unchanged");
                memcpy((void *)nexus_boot_setup_status.after, after, sizeof(after));
                scr_printf("\nCancelled. Setting unchanged.\n");
                nexus_boot_setup_status.phase = 7;
                SleepThread();
                return 0;
            }
            if (pressed & PAD_CROSS) break;
        }
        pause_poll();
    }
    if (config_transfer(0, fresh) || memcmp(fresh, before, sizeof(before)))
        return stop_error(3, "setting changed or reread failed before update");
    memcpy(desired, before, sizeof(desired));
    desired[0] = (desired[0] & (uint8_t)~3u) | 2u;
    nexus_boot_setup_status.phase = 4;
    nexus_boot_setup_status.writes_attempted = 1;
    if (config_transfer(1, desired))
        return stop_error(4, "setting update was not confirmed");
    if (config_transfer(0, after) || memcmp(after, desired, sizeof(after)))
        return stop_error(5, "setting readback did not match");
    memcpy((void *)nexus_boot_setup_status.after, after, sizeof(after));
    nexus_boot_setup_status.enabled = 1;
    nexus_boot_setup_status.phase = 5;
    scr_printf("\nHDD boot enabled and checked. Other configuration bytes preserved.\n");
    scr_printf("Turn off the console, then start with the prepared drive.\n");
    SleepThread();
    return 0;
}
