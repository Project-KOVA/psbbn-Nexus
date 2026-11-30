/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#include "nexus_sonic_bootstrap.h"
#include <stddef.h>
#include <string.h>
static int equal_bounded(const char *value, const char *expected)
{
    size_t i;
    if (!value) return 0;
    for (i = 0; i < 254; i++) {
        if (value[i] != expected[i]) return 0;
        if (!expected[i]) return 1;
    }
    return 0;
}
int nx_sonic_bootstrap(int argc, char *const argv[], const struct nx_sonic_mount_ops *ops)
{
    static const char *const expected[] = {NX_SONIC_EXEC, "-cwd=pfs0:/neutrino",
        "-bsd=ata", "-bsdfs=exfat", "-dvd=" NX_SONIC_ISO};
    unsigned i;
    if (argc != 5 || !argv || !ops || !ops->rpc_init || !ops->filexio_init || !ops->mount_readonly)
        return NX_SONIC_ARGS;
    for (i = 0; i < 5; i++) if (!equal_bounded(argv[i], expected[i])) return NX_SONIC_ARGS;
    if (ops->rpc_init(ops->context) < 0) return NX_SONIC_RPC;
    if (ops->filexio_init(ops->context) < 0) return NX_SONIC_FILEXIO;
    if (ops->mount_readonly(ops->context, "pfs0:", NX_SONIC_PARTITION) < 0) return NX_SONIC_MOUNT;
    return NX_SONIC_OK;
}
int nx_sonic_iso_size(const char *path, int64_t actual)
{
    return equal_bounded(path, NX_SONIC_ISO) && actual >= 0 && (uint64_t)actual == NX_SONIC_BYTES;
}
int nx_sonic_game_id(const char *id) { return equal_bounded(id, "SLUS_207.18"); }
const char *nx_sonic_status_name(int status)
{
    static const char *const names[] = {"ready", "arguments", "RPC init", "fileXio init", "read-only PFS mount"};
    return status >= 0 && status <= NX_SONIC_MOUNT ? names[status] : "unknown";
}
