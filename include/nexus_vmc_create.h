/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_VMC_CREATE_H
#define NEXUS_VMC_CREATE_H
#include "ff.h"

enum nx_vmc_create_result {
    NX_VMC_CREATED = 0,
    NX_VMC_CREATE_EXISTS,
    NX_VMC_CREATE_PENDING,
    NX_VMC_CREATE_CANCELED,
    NX_VMC_CREATE_SOURCE,
    NX_VMC_CREATE_SPACE,
    NX_VMC_CREATE_IO
};

#define NX_VMC_CREATE_CHUNK 16384u

struct nx_vmc_create_source {
    void *context;
    unsigned int bytes;
    /* Read exactly length bytes from an already validated immutable blank card. */
    int (*read)(void *, unsigned int offset, void *, unsigned int length);
    int (*canceled)(void *);
};

/* The caller must exclusively own the mounted writable exFAT volume (drive 0)
 * for the entire call. Run on a worker. Workers may not share this workspace. */
int nx_vmc_create_shared(const FATFS *, const struct nx_vmc_create_source *,
                         unsigned char workspace[2 * NX_VMC_CREATE_CHUNK]);
int nx_vmc_create_shared_slot(const FATFS *, const struct nx_vmc_create_source *,
                             unsigned char workspace[2 * NX_VMC_CREATE_CHUNK], unsigned int slot);
int nx_vmc_create_ps1_pair(const FATFS *, unsigned char workspace[2 * NX_VMC_CREATE_CHUNK]);

#ifdef NX_VMC_CONSOLE_TRANSACTION
int nx_vmc_provision_ps1_pair(const FATFS *, unsigned char workspace[2 * NX_VMC_CREATE_CHUNK]);
/* Write an aligned, newly allocated card extent before publishing its metadata. */
int nx_vmc_stage_shared(const FIL *, const struct nx_vmc_create_source *, int *staged);
/* During planning, pages changed by the final rename publish after data. */
void nx_vmc_begin_publish(void);
#endif

#endif
