/* SPDX-License-Identifier: MIT. Local child transport, no global signal edits. */
#ifndef NEXUS_VMC_PROCESS_H
#define NEXUS_VMC_PROCESS_H
#include "nexus_vmc_client.h"
typedef struct {
    int pid,receive_fd,command_fd,stopped,reaped,exit_status,never_started,lost_child;
    unsigned int stop_requests,reap_successes,final_closes;
} nxvp_process;
void nxvp_init(nxvp_process *);
/* Trusted absolute helper/backing paths; no shell, block-device or installer
 * invocation. Owner serializes these APIs on the dashboard thread. Child closes
 * every inherited fd >=3. Require default SIGCHLD and exclusive reaper ownership;
 * a finite descriptor soft limit <=65536 is required.
 * Process/workspace lifetime extends through client CLOSED, including errors.
 * MORE transfers process retirement to the client even when spawn failed. */
int nxvp_start(nxvp_process *,nxvc_client *,const char *helper,const char *backing,
               nxv_u64 offset,nxv_u64 length,const char *card,nxv_u64 session);
#endif
