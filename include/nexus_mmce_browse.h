/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_MMCE_BROWSE_H
#define NEXUS_MMCE_BROWSE_H
/* Shared by the guest, Linux block ioctl and the resident IOP service. */
#define NX_MMCE_IOCTL 0x4e580503u
#define NX_MMCE_RPC 0x4e58
#define NX_MMCE_SERVICE 0x4e584d43
#define NX_MMCE_ABI 0x4e584d31u
enum { NX_MMCE_DIR_OPEN=1, NX_MMCE_DIR_NEXT, NX_MMCE_DIR_CLOSE, NX_MMCE_PREAD };
struct nx_mmce_browse {
    unsigned int abi, sequence, operation, cursor;
    unsigned int offset_lo, offset_hi, count;
    int result;
    unsigned int size_lo, size_hi, mode;
    unsigned char modified[8];
    char path[256];
    unsigned char data[2048];
    unsigned char padding[12]; /* Complete DMA cache lines on both processors. */
};
typedef char nx_mmce_packet_size_check[sizeof(struct nx_mmce_browse)==2368?1:-1];
#endif
