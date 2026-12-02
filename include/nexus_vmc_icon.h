/* SPDX-License-Identifier: MIT. Bounded read-only icon preparation. */
#ifndef NEXUS_VMC_ICON_H
#define NEXUS_VMC_ICON_H
#include "nexus_vmc.h"
#define NXVI_MODEL_BYTES 196608u
#define NXVI_WORKSPACE 237568u
enum { NXVI_FALLBACK=4 };
enum { NXVI_NO_SYS=1,NXVI_BAD_SYS,NXVI_NO_MODEL,NXVI_TOO_LARGE,NXVI_BAD_MODEL,NXVI_UNSUPPORTED_MODEL };
typedef union { nxv_u64 alignment; unsigned char bytes[NXVI_WORKSPACE]; } nxvi_workspace;
typedef struct nxvi_job nxvi_job;
typedef struct {
    const unsigned char *icon_sys,*model;
    nxv_u32 model_bytes,decoded_model_bytes,texture_bytes,reason;
    unsigned char title_sjis[65];
    nxv_u16 title_break;
    char model_name[33];
} nxvi_icon;
size_t nxvi_workspace_bytes(void);
/* Caller holds the card/session lease until this job AND all borrowed results
 * are finished. Normal icon only. No cache file or source file is written. */
int nxvi_begin(nxvi_workspace *,nxv_card *,nxv_save_ref,nxvi_job **);
int nxvi_step(nxvi_job *,unsigned int units); /* 1..8; <=8 bounded file reads */
/* OK has validated plain model data; FALLBACK retains checked title/sys when
 * available. UTF-8 conversion and native cache construction remain adapters. */
int nxvi_result(nxvi_job *,nxvi_icon *);
void nxvi_cancel(nxvi_job *);
#endif
