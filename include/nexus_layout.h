/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_LAYOUT_H
#define NEXUS_LAYOUT_H
#include "nexus_catalog.h"
enum nx_layout_result { NX_LAYOUT_OK, NX_LAYOUT_BAD, NX_LAYOUT_IO, NX_LAYOUT_LIMIT };
struct nx_hybrid_layout {
    uint64_t apa_end,recovery_offset,recovery_length,exfat_offset,exfat_length;
    uint32_t apa_headers;
};
int nx_hybrid_layout(const struct nx_reader *disk,struct nx_hybrid_layout *layout);
#endif
