/* SPDX-License-Identifier: MIT. Typed native job and renderer ownership bridge. */
#ifndef NEXUS_VMC_JOBS_H
#define NEXUS_VMC_JOBS_H
#include "nexus_vmc_amx.h"
#include "nexus_vmc_cache.h"
#define NXVJ_WORKSPACE 8192u
enum {NXVJ_ICON_LOAD=101,NXVJ_ICON_SYNC,NXVJ_ICON_CANCEL,NXVJ_INFORMATION,NXVJ_SYNC,NXVJ_INFO_DATA};
typedef union {nxv_u64 alignment;unsigned char bytes[NXVJ_WORKSPACE];} nxvj_workspace;
typedef struct nxvj_jobs nxvj_jobs;
typedef struct {void *amx;nxv_u64 epoch;} nxvj_scope;
typedef struct {nxv_u64 session,owner;nxv_u32 serial,slot;} nxvj_render_ref;
typedef struct {
    nxva_ops memory;
    /* Trusted native date conversion, including original local-time/clip rules.
     * Raw card timestamp is validated before this callback. Host tests use a
     * raw-calendar stand-in; no dashboard timezone behavior is installed. */
    int (*local_date)(void *,const unsigned char [8],int [6]);
} nxvj_ops;
nxvj_jobs *nxvj_init(nxvj_workspace *); /* once per global hook lifetime */
size_t nxvj_workspace_bytes(void);
/* Trusted lifecycle owner supplies the matching view/client/cache generation. */
int nxvj_bind(nxvj_jobs *,nxvg_view *,nxvc_client *,nxvk_cache *,nxv_u64 session,nxv_u64 owner);
int nxvj_page_open(nxvj_jobs *,nxvj_scope); /* separately tagged native userdata */
void nxvj_page_close(nxvj_jobs *,nxvj_scope); /* cancel jobs/discard files, retain renderer leases */
int nxvj_dispatch(nxvj_jobs *,nxvj_scope,const nxvj_ops *,int operation,const nxva_cell *,unsigned int supplied_cells);
int nxvj_poll(nxvj_jobs *,unsigned int units);
/* Optional global-hook bridge: own polling once per increasing nonzero frame;
 * prior is always called exactly once and its result is preserved. The actual
 * engine frame hook and prior-owner thunk are not registered by this library. */
int nxvj_frame(nxvj_jobs *,nxv_u64 frame,unsigned int units,int (*prior)(void *),void *);
void nxvj_retire(nxvj_jobs *,nxv_u64 session,nxv_u64 owner);
int nxvj_drained(nxvj_jobs *);
/* Called by scoped native FILE wrapper only after proving object identity.
 * object/epoch come from trusted engine lifecycle data, never script pointers.
 * Rebinding the same object requires actual prior renderer retirement first. */
int nxvj_render_bind(nxvj_jobs *,nxvj_scope,unsigned int logical_cache,nxv_u64 object,nxv_u64 object_epoch,nxvj_render_ref *,char path[1024]);
/* Native caller must prove the original renderer/read really retired. Page
 * destruction, cancel requests and elapsed time are not release fences. */
int nxvj_render_done(nxvj_jobs *,nxvj_render_ref);
#endif
