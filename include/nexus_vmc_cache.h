/* SPDX-License-Identifier: MIT. Private background cache publication/leases. */
#ifndef NEXUS_VMC_CACHE_H
#define NEXUS_VMC_CACHE_H
#include "nexus_vmc_browse.h"
#define NXVK_WORKSPACE 262144u
#define NXVK_SLOTS 27u
#define NXVK_LEASES 32u
#define NXVK_BLOB_MAX (964u+196608u)
enum {NXVK_CLOSED=0,NXVK_STARTING=1,NXVK_READY=2,NXVK_BUSY=3,NXVK_RETIRING=4,NXVK_FAULT=5};
typedef union {nxv_u64 alignment;unsigned char bytes[NXVK_WORKSPACE];} nxvk_workspace;
typedef struct nxvk_cache nxvk_cache;
typedef struct {nxv_u64 session,owner;nxv_u32 serial,slot;} nxvk_ticket;
typedef struct {nxvk_ticket ticket;nxv_u32 serial;} nxvk_lease;
nxvk_cache *nxvk_init(nxvk_workspace *); /* once, no reset while resources live */
size_t nxvk_workspace_bytes(void);
/* Trusted absolute helper/base paths, private base owned by effective uid and
 * not group/other writable. Unique session never reused. No card path accepted.
 * Same default SIGCHLD/sole-reaper/finite <=65536 fd bound as source transport.
 * MORE transfers retirement ownership, including a proven pre-fork failure. */
int nxvk_open(nxvk_cache *,const char *helper,const char *base,nxv_u64 session,nxv_u64 owner);
/* Each poll: <=units (1..8) nonblocking sends <=4096 bytes, one 32-byte receive,
 * one extra-byte drain probe and two WNOHANG reap checks; no filesystem writes. */
int nxvk_poll(nxvk_cache *,unsigned int units);
/* Copies the complete validated blob/properties into owned memory before
 * consuming the provider result. Fallback returns 4, leaves result unconsumed.
 * No asynchronous worker ever borrows the provider's buffer. */
int nxvk_submit(nxvk_cache *,nxvg_view *,nxvg_job_ref,nxvk_ticket *,nxvg_property *);
/* Poll before publication/acquire on each serialized UI frame.
 * One lease per renderer lifetime. The native owner must actually retire that
 * renderer/read before release. Release is exact-once, including after Back. */
int nxvk_acquire(nxvk_cache *,nxvk_ticket,nxvk_lease *,char path[1024],nxvg_property *);
int nxvk_release(nxvk_cache *,nxvk_lease);
int nxvk_discard(nxvk_cache *,nxvk_ticket);
void nxvk_retire(nxvk_cache *,nxv_u64 session,nxv_u64 owner);
int nxvk_state(const nxvk_cache *,int *status,unsigned int *actual_reaps,int *orphaned);
/* Original grid FILE path needs a scoped redirection to the acquired private
 * path. This API does not install FILE/FBUF hooks or renderer release fences. */
#endif
