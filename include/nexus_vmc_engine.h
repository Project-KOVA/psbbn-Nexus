/* SPDX-License-Identifier: MIT. Engine entry layer; routing activation is explicit. */
#ifndef NEXUS_VMC_ENGINE_H
#define NEXUS_VMC_ENGINE_H
enum {NXVE_THUMB=1,NXVE_GRID=2,NXVE_INFO=3};
/* Trusted future card/list route only. This checkpoint exposes no UI route and
 * calls neither function automatically from a script/native argument. */
int nxve_activate(const char *source_helper,const char *backing,const char *cache_helper,const char *cache_base);
int nxve_bind_page(void *amx,int kind,void *cache_owner_amx);
void nxve_retire(void);
int nxve_phase(void);
void nxve_run_all(void);
void nxve_icon_destructor(void *,int);
int nxve_set_option(void *,int *);
#endif
