/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Exact little-endian MIPS o32 Linux 2.4.17 PS2 adapter, not a generic stat ABI.
 */
#ifndef NEXUS_OLD_LINUX_H
#define NEXUS_OLD_LINUX_H
struct nx_linux_metadata {
    unsigned long long size,inode;
    unsigned int device,mode,mtime,ctime,rdevice;
};
int nx_linux_fstat64_metadata(int descriptor,struct nx_linux_metadata *metadata);
int nx_linux_fstat64_size(int descriptor,unsigned long long *size);
int nx_linux_block_capacity(int descriptor,unsigned long long *size);
int nx_linux_scsi_block_capacity(int descriptor,unsigned long long *size);
#endif
