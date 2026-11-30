/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_BLOCK_H
#define NEXUS_BLOCK_H
#include "nexus_catalog.h"
int nx_block_capacity(uint64_t bytes,uint32_t sectors,uint64_t *out);
int nx_scsi_block_capacity(uint64_t sectors64,uint32_t sectors,uint64_t *out);
int nx_block_range(uint64_t capacity,uint64_t offset,size_t bytes);
#endif
