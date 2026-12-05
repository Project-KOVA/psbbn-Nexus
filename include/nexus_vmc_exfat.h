/* SPDX-License-Identifier: MIT. Owned immutable exFAT read view, no device open.
 * Owner must exclude ALL writers to this exFAT volume and bind disk identity,
 * capacity, partition and generation throughout the adapter/session lifetime.
 * Advisory flock or matching timestamps alone do not satisfy that contract.
 */
#ifndef NEXUS_VMC_EXFAT_H
#define NEXUS_VMC_EXFAT_H
#include "nexus_vmc.h"
#include "nexus_catalog.h"
#define NXVX_WORKSPACE 73728u
typedef union { nxv_u64 alignment; unsigned char bytes[NXVX_WORKSPACE]; } nxvx_workspace;
typedef struct nxvx_adapter nxvx_adapter;
typedef struct {
    void *context;
    nxv_u64 cookie;
    int (*live)(void *,nxv_u64); /* 1 same immutable owner, 0 stale, negative I/O */
    int (*canceled)(void *);
    void (*release)(void *,nxv_u64);
} nxvx_owner;
size_t nxvx_workspace_bytes(void);
/* filename is one ASCII component under VMC/. No path traversal or recursion
 * is interpreted by this API. Open/lookup runs on a background serialized job.
 * MORE transfers the already-acquired owner to this adapter; failure does not. */
/* Do not reuse this workspace while its source/session/worker leases exist.
 * Close only through final session retirement; this API is externally serialized. */
int nxvx_open(nxvx_workspace *,const struct nx_reader *,nxv_u64 offset,nxv_u64 length,
              const char *filename,const nxvx_owner *,nxvx_adapter **);
int nxvx_open_fixed(nxvx_workspace *,const struct nx_reader *,nxv_u64 offset,nxv_u64 length,
                    unsigned int slot,const nxvx_owner *,nxvx_adapter **);
/* Validate at most 1..64 file clusters per call; require >=4 KiB exFAT clusters.
 * The cluster map removes repeated FAT walks from raw payload reads. */
int nxvx_step(nxvx_adapter *,unsigned int units);
int nxvx_source(nxvx_adapter *,nxv_source *);
/* Bind this to nxvb_open's source release, after all jobs/results have retired. */
void nxvx_close(void *);
#endif
