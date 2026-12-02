/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_PS1_ART_H
#define NEXUS_PS1_ART_H
#include <stddef.h>
#define NX_PS1_PNG_MAX (320u*1024u)
/* Input: noninterlaced 8-bit RGB/RGBA PNG, up to 512 pixels per side.
 * Frame: exact approved 256x256 RGBA template. Output is newly allocated. */
int nx_ps1_frame_png(const void *frame,size_t frame_bytes,const void *cover,size_t cover_bytes,
                     unsigned char **out,size_t *bytes);
#endif
