/* SPDX-License-Identifier: MIT. Stock Browse data/provider model, no AMX casts. */
#ifndef NEXUS_VMC_BROWSE_H
#define NEXUS_VMC_BROWSE_H
#include "nexus_vmc_client.h"
#define NXVG_WORKSPACE 8192u
enum { NXVG_INFO=1,NXVG_ICON=2,NXVG_CARDS=3,NXVG_CARD=4,NXVG_SAVE=5 };
typedef union {nxv_u64 alignment;unsigned char bytes[NXVG_WORKSPACE];} nxvg_workspace;
typedef struct nxvg_view nxvg_view;
typedef struct {nxv_u64 session,owner;nxv_u32 serial,slot;} nxvg_job_ref;
typedef struct {nxv_u64 session;nxv_u32 kind,index;} nxvg_location;
typedef struct {int is_text;nxv_u32 number;char text[256];} nxvg_value;
typedef struct {
    char directory[256],title[256],line1[256],line2[256];
    nxv_u32 mode,attributes,logical_bytes,allocated_clusters,file_count,icon_reason;
    unsigned char created[8],modified[8];
} nxvg_property;
/* Return exact UTF-8 byte length (excluding NUL), or negative. Trusted bounded
 * native codec adapter; output is still checked for termination/UTF-8/control. */
typedef int (*nxvg_codec)(void *,const unsigned char *,unsigned int,char *,unsigned int);
nxvg_view *nxvg_init(nxvg_workspace *); /* once per owner lifetime */
size_t nxvg_workspace_bytes(void);
int nxvg_bind(nxvg_view *,nxvc_client *,nxv_u64 session,nxv_u64 owner,nxvg_codec,void *);
int nxvg_tick(nxvg_view *,unsigned int units);
void nxvg_retire(nxvg_view *,nxv_u64 session,nxv_u64 owner);
int nxvg_drained(nxvg_view *);
/* Nine stock datGetData fields; 0 is a UI-only selection bit. */
int nxvg_field(nxvg_view *,nxv_u64 session,nxv_u64 owner,nxv_u32 index,unsigned int field,nxvg_value *);
int nxvg_select(nxvg_view *,nxv_u64 session,nxv_u64 owner,nxv_u32 index,int selected);
int nxvg_static_field(const char *label,const char *locator,unsigned int field,nxvg_value *);
/* Every reserved scheme spelling is owned. Mutation always returns -9; invalid
 * reserved input never falls through to ordinary MC/PS1/path dispatch. */
int nxvg_route(const char *,int mutation,nxvg_location *);
int nxvg_start(nxvg_view *,nxv_u64 session,nxv_u64 owner,nxv_u32 index,int kind,nxvg_job_ref *);
int nxvg_info(nxvg_view *,nxvg_job_ref,nxvg_property *);
/* Raw .sys + validated unpacked model is the stock ico_conf/ico_file layout.
 * Borrow only for serialized use/copy. An asynchronous publisher must own a
 * bounded copy and independent retirement/cache-slot leases; none are supplied
 * by this model. Never keep this pointer across consume/cancel/retire/tick. */
int nxvg_cache(nxvg_view *,nxvg_job_ref,const unsigned char **bytes,nxv_u32 *length,nxvg_property *);
int nxvg_consume(nxvg_view *,nxvg_job_ref);
int nxvg_cancel(nxvg_view *,nxvg_job_ref);
#endif
