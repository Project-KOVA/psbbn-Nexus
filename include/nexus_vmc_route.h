/* SPDX-License-Identifier: MIT. Scoped synthetic-card preview route. */
#ifndef NEXUS_VMC_ROUTE_H
#define NEXUS_VMC_ROUTE_H
int nxvr_dat_open(void *,int *);
int nxvr_dat_sync(void *,int *);
int nxvr_dat_num(void *,int *);
int nxvr_dat_fields(void *,int *);
int nxvr_dat_get(void *,int *);
int nxvr_dat_update(void *,int *);
int nxvr_dat_close(void *,int *);
int nxvr_xml_load(void *,int *);
int nxvr_attach(void *,int *);
int nxvr_recv(void *,int *);
int nxvr_send(void *,int *);
int nxvr_set_pub(void *,int *);
int nxvr_get_pub(void *,int *);
int nxvr_icon_load(void *,int *);
int nxvr_icon_sync(void *,int *);
int nxvr_icon_cancel(void *,int *);
int nxvr_set_option(void *,int *);
int nxvr_free(void *,int *);
void nxvr_run_all(void);
#endif
