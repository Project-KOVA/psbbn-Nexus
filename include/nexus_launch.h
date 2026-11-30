/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_LAUNCH_H
#define NEXUS_LAUNCH_H
#include "nexus_catalog.h"
#include "nexus_exfat.h"

enum nx_launch_backend { NX_LAUNCH_NEUTRINO = 1, NX_LAUNCH_OPL = 2 };
enum nx_launch_result {
    NX_LAUNCH_OK, NX_LAUNCH_INVALID, NX_LAUNCH_STALE, NX_LAUNCH_SOURCE,
    NX_LAUNCH_UNAVAILABLE, NX_LAUNCH_CHANGED, NX_LAUNCH_IO
};
/* Explicit binding: NXCAT001's source label alone is not a volume identity.
 * Geometry/serial detect an unintended source; they are not cryptographic IDs. */
struct nx_launch_source {
    char source[NX_SOURCE_BYTES];
    uint64_t disk_bytes, exfat_offset, exfat_bytes, volume_bytes;
    uint32_t serial;
    unsigned usb;
};
/* In-process contract only; do not serialize a C struct as an on-disk ABI. */
struct nx_launch_request {
    uint32_t version, backend;
    uint64_t record_id, generation, size, modified_token;
    struct nx_launch_source volume;
    char relative_path[NX_PATH_BYTES], game_id[16], boot_path[NX_BOOT_BYTES];
};
int nx_launch_select(const struct nx_catalog *catalog, uint64_t id,
    uint64_t generation, const struct nx_launch_source *source,
    struct nx_launch_request *request);
/* Read-only preparation on a writer-quiesced source. Never transfers control.
 * The native receiver must independently revalidate at an eventual launch. */
int nx_launch_resolve(const struct nx_reader *disk,
    const struct nx_launch_request *request);
struct nx_hybrid_layout;
/* Reuse the freshly validated layout and open volume from the same locked
 * launch operation on a writer-quiesced source. */
int nx_launch_resolve_volume(struct nx_exfat *volume,
    const struct nx_hybrid_layout *layout, const struct nx_launch_request *request);
const char *nx_launch_result_name(int result);
#endif
