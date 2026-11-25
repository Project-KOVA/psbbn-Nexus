/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_CATALOG_H
#define NEXUS_CATALOG_H
#include <stddef.h>
#include <stdint.h>

#ifndef NX_MAX_RECORDS
#define NX_MAX_RECORDS 4096u
#endif
#define NX_PATH_BYTES 1024u
#define NX_TITLE_BYTES 256u
#define NX_BOOT_BYTES 256u
#define NX_SOURCE_BYTES 64u
#ifndef NX_MAX_CATALOG_BYTES
#define NX_MAX_CATALOG_BYTES (16u * 1024u * 1024u)
#endif

enum nx_state { NX_PENDING, NX_DISCOVERED, NX_MISSING, NX_UNRECOGNIZED, NX_UNREADABLE };
enum nx_probe_result { NX_ISO_OK, NX_ISO_UNKNOWN, NX_ISO_MALFORMED, NX_ISO_IO };
struct nx_reader {
    void *context;
    uint64_t size;
    int (*read_at)(void *context, uint64_t offset, void *buffer, size_t size);
};
struct nx_iso_info {
    char game_id[16];
    char boot_path[NX_BOOT_BYTES];
    uint64_t bytes_read;
};
struct nx_record {
    uint64_t id, size, mtime_ns;
    uint32_t state, probe_result, stable;
    char path[NX_PATH_BYTES], title[NX_TITLE_BYTES], game_id[16], boot_path[NX_BOOT_BYTES];
};
struct nx_catalog {
    uint64_t generation, next_id;
    uint32_t count;
    char source[NX_SOURCE_BYTES];
    struct nx_record *records;
};
/* Caller supplies NX_MAX_RECORDS record capacity and publishes only after a
 * complete source enumeration. Stable is cleared if the file changes in probe. */
struct nx_scan {
    struct nx_catalog *catalog;
    unsigned char seen[NX_MAX_RECORDS];
    uint64_t probed, bytes_read, files;
};
typedef int (*nx_probe_fn)(void *context, struct nx_iso_info *info, int *stable);
void nx_scan_init(struct nx_scan *scan, struct nx_catalog *catalog);
int nx_scan_observe(struct nx_scan *scan, const char *path, const char *title,
                    uint64_t size, uint64_t mtime_ns, nx_probe_fn probe, void *context);
void nx_scan_finish(struct nx_scan *scan);
int nx_iso_probe(const struct nx_reader *reader, struct nx_iso_info *info);
int nx_utf8(const char *text, size_t limit);
int nx_relative_path(const char *text);
int nx_catalog_encode(const struct nx_catalog *catalog, unsigned char **data, size_t *size);
int nx_catalog_decode(const unsigned char *data, size_t size, struct nx_catalog *catalog);
void nx_catalog_free(struct nx_catalog *catalog);
const char *nx_state_name(uint32_t state);
#endif
