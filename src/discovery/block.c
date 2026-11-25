/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#include "nexus_block.h"
int nx_block_capacity(uint64_t bytes,uint32_t sectors,uint64_t *out)
{
    if(!out||!sectors||bytes!=(uint64_t)sectors*512||bytes>INT64_MAX)return -1;
    *out=bytes;return 0;
}
int nx_block_range(uint64_t capacity,uint64_t offset,size_t bytes)
{return offset<=capacity&&(uint64_t)bytes<=capacity-offset?0:-1;}
