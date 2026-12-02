/* SPDX-License-Identifier: MIT. Scoped stock-native dat and mutation adapter. */
#ifndef NEXUS_VMC_AMX_H
#define NEXUS_VMC_AMX_H
#include "nexus_vmc_browse.h"
typedef int nxva_cell;
enum { NXVA_SYNC=1,NXVA_NUM,NXVA_FIELDS,NXVA_GET,NXVA_UPDATE,NXVA_CLOSE,
       NXVA_COPY,NXVA_MOVE,NXVA_COPY_FOLDER,NXVA_DELETE,NXVA_MKDIR,NXVA_FORMAT };
typedef struct {nxv_u32 heap,stack,top,extent;} nxva_bounds;
/* Trusted engine thunks, serialized with the provider. snapshot supplies a
 * loader-validated data extent, not a script argument. address maps a checked
 * whole-cell span. forward calls the previously owned native, unchanged. */
typedef struct {
    void *context;
    int (*snapshot)(void *,void *,nxva_bounds *);
    int (*address)(void *,void *,nxv_u32,nxva_cell **);
    void (*raise)(void *,void *,int);
    int (*forward)(void *,int,void *,const nxva_cell *);
} nxva_ops;
typedef struct {
    void *amx;nxvg_view *view;nxvc_client *client;
    nxv_u64 session,owner,epoch,last_epoch;
    int bound,closed;
} nxva_page;
void nxva_init(nxva_page *); /* once per userdata storage lifetime */
int nxva_bind(nxva_page *,void *,nxv_u64 epoch,nxvg_view *,nxvc_client *,nxv_u64 session,nxv_u64 owner);
/* The trusted binder must supply the client actually bound to this view. */
void nxva_dispose(nxva_page *,nxv_u64 epoch); /* keeps a tombstone; no source release */
/* page=NULL denotes an ordinary unowned call. Epoch must come from a separately
 * tagged script binding. supplied_cells is a trusted interpreter/frame bound,
 * never params[0]/4. Native trampoline/frame validation is still required. */
int nxva_dispatch(nxva_page *,nxv_u64 epoch,const nxva_ops *,int operation,
                  void *amx,const nxva_cell *params,unsigned int supplied_cells);
#endif
