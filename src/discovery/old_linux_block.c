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
static int block_capacity(int descriptor,unsigned long long *size,int scsi)
{
    uint64_t capacity=0,checked;unsigned int sectors=0;
    typedef char query_word_32[sizeof(sectors)==4?1:-1];
    (void)sizeof(query_word_32);
    if(ioctl(descriptor,NX_BLKGETSIZE64,&capacity)||ioctl(descriptor,NX_BLKGETSIZE,&sectors))return -1;
    /* This kernel's sd_ioctl uses blk_ioctl, which returns sectors for both
     * requests. The matching IDE handler returns bytes for BLKGETSIZE64. */
    if(scsi?nx_scsi_block_capacity(capacity,sectors,&checked):
            nx_block_capacity(capacity,sectors,&checked))return -1;
    *size=checked;return 0;
}
int nx_linux_block_capacity(int descriptor,unsigned long long *size)
{
    return block_capacity(descriptor,size,0);
}
int nx_linux_scsi_block_capacity(int descriptor,unsigned long long *size)
{
    return block_capacity(descriptor,size,1);
}
