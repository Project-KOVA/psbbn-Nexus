/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_SONIC_OPL_H
#define NEXUS_SONIC_OPL_H
#include <stdint.h>

#define NX_SONIC_OPL_ARG "NXOPL1"
enum { NX_OPL_MAX_FRAGMENTS = 64 };

struct nx_opl_fragment {
    uint64_t sector;
    uint32_t count;
} __attribute__((packed));

/* The SDK reports whole allocated clusters. Trim only the last extent to EOF. */
int nx_opl_fragment_map(struct nx_opl_fragment *map, unsigned fragments,
                        uint64_t iso_bytes, int *needs_lba48);
int nx_sonic_opl_prepare(int shared_card);
int nx_sonic_neutrino_vmc(void *bd_settings, void *mc_settings);
int nx_sonic_opl_launch(const char *path, const char *id, int64_t bytes, uint32_t layer1,
                       unsigned display, unsigned compatibility, int shared_card);
#endif
