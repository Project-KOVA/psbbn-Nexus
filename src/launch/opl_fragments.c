/* SPDX-License-Identifier: MIT */
#include "nexus_sonic_opl.h"

int nx_opl_fragment_map(struct nx_opl_fragment *map, unsigned fragments,
                        uint64_t iso_bytes, int *needs_lba48)
{
    const uint64_t ata_limit = UINT64_C(1) << 48;
    const uint64_t lba28 = UINT64_C(1) << 28;
    const unsigned max_cluster_sectors = (32u * 1024 * 1024) / 512;
    if (!map || !needs_lba48 || !fragments || fragments > NX_OPL_MAX_FRAGMENTS ||
        !iso_bytes || iso_bytes % 2048) return 0;
    uint64_t remaining = iso_bytes / 512;
    int extended = 0;
    uint32_t final_count = 0;
    for (unsigned i = 0; i < fragments; ++i) {
        uint64_t start = map[i].sector;
        uint32_t count = map[i].count;
        if (!start || start >= ata_limit || !count || count > ata_limit - start) return 0;
        for (unsigned j = 0; j < i; ++j) {
            uint64_t other = map[j].sector;
            if (start < other + map[j].count && other < start + count) return 0;
        }
        if (i + 1 == fragments) {
            if (count < remaining || count - remaining >= max_cluster_sectors) return 0;
            final_count = count = (uint32_t)remaining;
        } else if (count >= remaining) return 0;
        if (start + count > lba28) extended = 1;
        remaining -= count;
    }
    map[fragments - 1].count = final_count;
    *needs_lba48 = extended;
    return 1;
}
