/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT. PS2SDK operations are confined to this binding. */
#define NEWLIB_PORT_AWARE
#include "nexus_sonic_bootstrap.h"
#include <debug.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <kernel.h>
#include <osd_config.h>
#include <sifrpc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char last_loader_message[512];
static int last_message_is_error;

void nx_sonic_native_log(const char *format, ...)
{
    char message[sizeof(last_loader_message)];
    va_list args;
    int length;
    int is_error;

    va_start(args, format);
    length = vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (length <= 0) return;

    fputs(message, stdout);
    is_error = strncmp(message, "ERROR:", 6) == 0;
    if (is_error || (!last_message_is_error && message[0] != '\n')) {
        strcpy(last_loader_message, message);
        last_message_is_error = is_error;
    }
}

static int rpc_init(void *unused)
{ (void)unused; SifInitRpc(0); return 0; }
static int filexio_init(void *unused)
{ (void)unused; return fileXioInit(); }
static int mount_readonly(void *unused, const char *device, const char *partition)
{ (void)unused; return fileXioMount(device, partition, FIO_MT_RDONLY); }

void nx_sonic_native_set_english(void)
{
    ConfigParam config;

    // Match the PS2SDK language field selection used in the PSBBN-MMCE v09 fix.
    GetOsdConfigParam(&config);
    if (config.version == 0) {
        if (config.japLanguage == LANGUAGE_ENGLISH) return;
        config.japLanguage = LANGUAGE_ENGLISH;
    } else {
        if (config.language == LANGUAGE_ENGLISH) return;
        config.language = LANGUAGE_ENGLISH;
    }
    SetOsdConfigParam(&config);
}

_Noreturn void nx_sonic_native_failure(const char *stage)
{
    init_scr();
    scr_printf("\n\n\n  PSBBN-Nexus: Sonic Heroes\n\n  Launch stopped: %s\n\n", stage);
    if (last_loader_message[0]) scr_printf("  Last loader message: %s\n", last_loader_message);
    scr_printf("  Power off normally when possible.\n  Hold Triangle on the next cold boot for recovery.\n");
    for (;;) SleepThread();
}

int nx_sonic_native_begin(int argc, char *argv[])
{
    const struct nx_sonic_mount_ops ops = {rpc_init, filexio_init, mount_readonly, 0};
    int result = nx_sonic_bootstrap(argc, argv, &ops);
    if (result != NX_SONIC_OK) nx_sonic_native_failure(nx_sonic_status_name(result));
    return 0;
}
