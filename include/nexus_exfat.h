/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_EXFAT_H
#define NEXUS_EXFAT_H
#include "nexus_catalog.h"
enum nx_exfat_result { NX_EX_OK, NX_EX_END, NX_EX_BAD, NX_EX_IO, NX_EX_LIMIT, NX_EX_UNSUPPORTED };
struct nx_exfat_file {
    uint32_t cluster;
    uint64_t length,valid_length,modified_token;
    unsigned contiguous,directory,root;
    uint32_t created_datetime;
    unsigned char created_10ms;
};
struct nx_exfat {
    struct nx_reader input;
    uint64_t offset,length,io_bytes,chain_steps;
    uint32_t sector,cluster_bytes,fat_sector,fat_sectors,heap_sector,clusters,root_cluster,serial;
    uint32_t cached_fat_sector;
    unsigned char fat_cache[4096];
    struct nx_exfat_file bitmap;
    unsigned bitmap_ready;
};
typedef int (*nx_exfat_visitor)(void *context,const char *relative,const struct nx_exfat_file *file);
int nx_exfat_open(struct nx_exfat *volume,const struct nx_reader *input,uint64_t offset,uint64_t length);
int nx_exfat_read(struct nx_exfat *volume,const struct nx_exfat_file *file,uint64_t offset,void *data,size_t size);
/* Dedicated streaming owner: caller serializes access to its private volume.
 * Per-request budgets replace cumulative scan budgets only on this API. */
struct nx_exfat_cursor {
    struct nx_exfat_file file;
    uint32_t cluster,slow,fast;
    uint64_t index;
    unsigned cycle_active;
};
void nx_exfat_cursor_init(struct nx_exfat_cursor *cursor,const struct nx_exfat_file *file);
int nx_exfat_cursor_read(struct nx_exfat *volume,struct nx_exfat_cursor *cursor,
                         uint64_t offset,void *data,size_t size);
int nx_exfat_walk(struct nx_exfat *volume,nx_exfat_visitor visitor,void *context);
/* Visit files below an ASCII folder path, with case-insensitive matching. */
int nx_exfat_walk_under(struct nx_exfat *volume,const char *folder,nx_exfat_visitor visitor,void *context);
#endif
