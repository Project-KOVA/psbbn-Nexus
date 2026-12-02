/* SPDX-License-Identifier: MIT
 * Nexus Browse session ownership. Calls/core use are externally serialized;
 * this is not a mutex. No callbacks may reenter. See VMC-SESSION-V01.md.
 */
#ifndef NEXUS_VMC_SESSION_H
#define NEXUS_VMC_SESSION_H
#include "nexus_vmc.h"

#define NXVB_WORKSPACE (NXV_WORKSPACE+2048u)
#define NXVB_LOCATOR_BYTES 36u
enum { NXVB_LIST=1, NXVB_ICON=2, NXVB_PROPERTY=3 };
enum { NXVB_CLOSED=0, NXVB_LIVE=1, NXVB_RETIRING=2 };
enum { NXVB_PASSTHROUGH=3, NXVB_READ_ONLY=-9 };
typedef union { nxv_u64 alignment; unsigned char bytes[NXVB_WORKSPACE]; } nxvb_workspace;
typedef struct nxvb_session nxvb_session;
typedef struct { nxv_u64 session; nxv_u32 serial,slot; } nxvb_lease;
typedef void (*nxvb_release)(void *context);

/* Initialize ONCE for the owner's lifetime; never reset while refs may exist. */
nxvb_session *nxvb_init(nxvb_workspace *);
size_t nxvb_workspace_bytes(void);
/* Successful MORE transfers source lifetime to the session until release().
 * Failure transfers nothing. Tags must increase strictly across reopenings. */
int nxvb_open(nxvb_session *,const nxv_source *,nxv_u64 tag,nxvb_release,void *);
int nxvb_acquire(nxvb_session *,int job_kind,nxvb_lease *);
/* One logical executor at a time. Card pointer valid only between claim/yield.
 * No core call may overlap ANY coordinator call; serialize outside this API. */
int nxvb_claim(nxvb_session *,nxvb_lease,nxv_card **);
int nxvb_yield(nxvb_session *,nxvb_lease);
/* Adapter calls only after ACTUAL worker retirement/join, never abort/release
 * request, poll completion or timeout. No native pointer is stored here. */
int nxvb_joined(nxvb_session *,nxvb_lease,int result_pending);
/* Joined results retain a lease until consumed. Check before copying results;
 * consume after copying. Retiring sessions never publish a late completion. */
int nxvb_publishable(nxvb_session *,nxvb_lease);
int nxvb_consume(nxvb_session *,nxvb_lease);
void nxvb_retire(nxvb_session *);
int nxvb_state(const nxvb_session *,unsigned int *outstanding);
/* Session-bound save locators, not paths. Read-only rejection owns every
 * spelling of the reserved scheme; unrelated URLs return PASSTHROUGH. */
int nxvb_locator(nxvb_session *,nxv_save_ref,char *,size_t);
int nxvb_route(nxvb_session *,const char *,int mutation,nxv_save_ref *);
#endif
