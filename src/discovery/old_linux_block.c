/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Read-only capacity queries; ioctl values generated from the pinned kernel ABI.
 */
#include "nexus_old_linux.h"
#include "nexus_block.h"
#include "nexus_abi_numbers.h"
#include <sys/ioctl.h>
int nx_linux_block_capacity(int descriptor,unsigned long long *size)
{
    uint64_t bytes=0,checked;unsigned int sectors=0;
    typedef char query_word_32[sizeof(sectors)==4?1:-1];
    (void)sizeof(query_word_32);
    if(ioctl(descriptor,NX_BLKGETSIZE64,&bytes)||ioctl(descriptor,NX_BLKGETSIZE,&sectors)||
       nx_block_capacity(bytes,sectors,&checked))return -1;
    *size=checked;return 0;
}
