/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT. First fixed-title native adapter, no disk writes. */
#ifndef NEXUS_SONIC_BOOTSTRAP_H
#define NEXUS_SONIC_BOOTSTRAP_H
#include <stdint.h>
#define NX_SONIC_PARTITION "hdd0:PP.NEXUS.SLUS_207.18"
#define NX_SONIC_EXEC NX_SONIC_PARTITION ":pfs:/neutrino/neutrino.elf"
#define NX_SONIC_ISO "ata0:/DVD/SLUS_207.18.Sonic Heroes.iso"
#define NX_SONIC_BYTES UINT64_C(4698767360)
enum nx_sonic_status { NX_SONIC_OK, NX_SONIC_ARGS, NX_SONIC_RPC, NX_SONIC_FILEXIO, NX_SONIC_MOUNT };
struct nx_sonic_mount_ops {
    int (*rpc_init)(void *);
    int (*filexio_init)(void *);
    int (*mount_readonly)(void *, const char *, const char *);
    void *context;
};
int nx_sonic_bootstrap(int argc, char *const argv[], const struct nx_sonic_mount_ops *ops);
int nx_sonic_iso_size(const char *path, int64_t actual);
int nx_sonic_game_id(const char *id);
const char *nx_sonic_status_name(int status);
int nx_sonic_native_begin(int argc, char *argv[]);
_Noreturn void nx_sonic_native_failure(const char *stage);
void nx_sonic_native_log(const char *format, ...);
void nx_sonic_native_set_english(void);
#endif
