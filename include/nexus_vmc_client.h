/* SPDX-License-Identifier: MIT. Serialized nonblocking dashboard-side client. */
#ifndef NEXUS_VMC_CLIENT_H
#define NEXUS_VMC_CLIENT_H
#include "nexus_vmc_wire.h"
#define NXVC_WORKSPACE 229376u
enum { NXVC_CLOSED=0,NXVC_LOADING=1,NXVC_IDLE=2,NXVC_WAITING=3,NXVC_RESULT=4,NXVC_RETIRING=5 };
#define NXVC_AGAIN (-100)
typedef union { nxv_u64 alignment;unsigned char bytes[NXVC_WORKSPACE]; } nxvc_workspace;
typedef struct nxvc_client nxvc_client;
typedef struct {
    void *context;
    /* Exact nonblocking counts; AGAIN is temporary. 0 read is EOF. */
    int (*read)(void *,void *,unsigned int);
    int (*write)(void *,const void *,unsigned int);
    /* 0 running, 1 actually reaped (or no child ever created), negative error. */
    int (*reap)(void *,int *exit_status);
    void (*stop)(void *); /* asynchronous; no global signal disposition changes */
    void (*close)(void *); /* final transport release, after reap */
} nxvc_io;
nxvc_client *nxvc_init(nxvc_workspace *); /* once; never reset live workspaces */
size_t nxvc_workspace_bytes(void);
int nxvc_available(nxvc_client *,nxv_u64 next_session);
int nxvc_open(nxvc_client *,const nxvc_io *,nxv_u64 session);
/* At most 1..8 reads of <=4 KiB plus one 1-byte drain probe; one command write
 * and two nonblocking reap checks. No sleeps, blocking waits or UI callbacks. */
int nxvc_poll(nxvc_client *,unsigned int units);
int nxvc_request(nxvc_client *,nxv_u64 session,unsigned int opcode,nxv_u32 index,nxv_u32 *request);
/* Borrowed data valid only until consume, retire, open or the next poll.
 * Poll before reading/publishing in each UI frame. No partial initial list. */
int nxvc_card(nxvc_client *,nxv_u64 session,nxv_info *);
int nxvc_save(nxvc_client *,nxv_u64 session,nxv_u32 index,unsigned char out[NXVW_SAVE_BYTES]);
int nxvc_result(nxvc_client *,nxv_u64 session,nxvw_frame *,const unsigned char **payload);
int nxvc_consume(nxvc_client *,nxv_u64 session,nxv_u32 request);
void nxvc_retire(nxvc_client *,nxv_u64 session);
int nxvc_state(const nxvc_client *,int *last_status,int *exit_status);
#endif
