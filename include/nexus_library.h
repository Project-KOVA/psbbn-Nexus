/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_LIBRARY_H
#define NEXUS_LIBRARY_H
#include "nexus_launch.h"
#define NX_LIBRARY_ROOT "/opt0/bn/nexus/library"
#define NX_LIBRARY_RUNTIME "PP.NEXUS.RUNTIME"
#define NX_LIBRARY_URI "pfs:/" NX_LIBRARY_RUNTIME
#define NX_LIBRARY_EXEC "hdd0:" NX_LIBRARY_RUNTIME ":pfs:/neutrino/neutrino.elf"
#define NX_LIBRARY_TOKEN_BYTES 177u
#define NX_LIBRARY_VOLUME_IOCTL 0x4e580001u
#define NX_LIBRARY_USB_ID UINT64_C(0x8000000000000000)
#define NX_LIBRARY_USB_TOKEN_PATH "usb:"
struct nx_library_volume { uint64_t offset, bytes; uint32_t serial, reserved; };
/* A maximum 176 plaintext bytes becomes <=248 bytes after DES/base64. */
int nx_library_token(const struct nx_launch_request *request, const char *settings,
                     char out[NX_LIBRARY_TOKEN_BYTES]);
int nx_library_uri(uint64_t id, char out[40]);
int nx_library_id(const char *uri, uint64_t *id);
int nx_library_publish(const struct nx_catalog *catalog, const struct nx_launch_source *source, int (*query)(void *,const char *),
                        void *context, const unsigned *core_masks, unsigned *published);
#endif
