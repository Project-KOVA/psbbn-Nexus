/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_PS1_LIBRARY_H
#define NEXUS_PS1_LIBRARY_H
#include "nexus_ps1.h"
#include "nexus_exfat.h"
#define NX_PS1_RECORDS 256u
#define NX_PS1_CATALOG_MAX 524288u
#define NX_PS1_ROOT "/opt0/bn/nexus/library/ps1"
#define NX_PS1_RUNTIME "PP.NEXUS.PSX"
struct nx_ps1_record {
    uint64_t id,size,modified;
    uint32_t state;
    char path[NX_PATH_BYTES],title[NX_TITLE_BYTES],serial[12];
    unsigned char header[20];
};
struct nx_ps1_catalog {
    uint64_t generation,next_id,offset,volume_bytes;
    uint32_t count,serial;
    unsigned char marker[16];
    struct nx_ps1_record *records;
};
struct nx_ps1_info { char serial[12]; unsigned char header[20]; };
int nx_ps1_probe(const struct nx_reader *file,struct nx_ps1_info *out);
int nx_ps1_catalog_valid(const struct nx_ps1_catalog *catalog);
int nx_ps1_catalog_encode(const struct nx_ps1_catalog *catalog,unsigned char **out,size_t *bytes);
int nx_ps1_catalog_decode(const void *bytes,size_t size,struct nx_ps1_catalog *out);
void nx_ps1_catalog_free(struct nx_ps1_catalog *catalog);
int nx_ps1_catalog_select(const struct nx_ps1_catalog *catalog,uint64_t id,uint64_t generation,struct nx_ps1_request *out);
int nx_ps1_uri(uint64_t id,char out[40]);
int nx_ps1_uri_id(const char *uri,uint64_t *id);
/* No source writes. Runtime/card availability checks are separate from VCD
 * validity. Failure never creates a launch token. */
int nx_ps1_resolve(struct nx_exfat *volume,const struct nx_ps1_request *request);
int nx_ps1_resolve_set(struct nx_exfat *volume,const struct nx_ps1_request *request);
int nx_ps1_file_find(struct nx_exfat *volume,const char *path,struct nx_exfat_file *out);
int nx_ps1_marker(struct nx_exfat *volume,unsigned char out[16]);
int nx_ps1_dependencies(struct nx_exfat *volume,const struct nx_ps1_request *request);
int nx_ps1_firmware(struct nx_exfat *volume);
int nx_ps1_cards(struct nx_exfat *volume,const struct nx_ps1_request *request);
int nx_ps1_shared_cards(struct nx_exfat *volume);
int nx_ps1_publish(const struct nx_ps1_catalog *catalog,const unsigned char *available,
                   int (*query)(void *,const char *),void *context,unsigned *published);
#endif
