/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT: Nexus-owned launch preparation, no execution. */
#include "nexus_launch.h"
#include "nexus_layout.h"
#include <string.h>

static int valid_source(const struct nx_launch_source *s)
{
    return s && s->source[0] && nx_utf8(s->source, sizeof(s->source)) &&
        s->disk_bytes && s->exfat_bytes && s->volume_bytes && s->volume_bytes <= s->exfat_bytes &&
        s->exfat_offset < s->disk_bytes &&
        s->exfat_bytes <= s->disk_bytes - s->exfat_offset;
}
static int iso_path(const char *path)
{
    size_t n;
    if (!nx_relative_path(path) || strchr(path, ':')) return 0;
    n = strlen(path);
    return n > 4 && path[n-4] == '.' &&
        (path[n-3] == 'i' || path[n-3] == 'I') &&
        (path[n-2] == 's' || path[n-2] == 'S') &&
        (path[n-1] == 'o' || path[n-1] == 'O');
}
int nx_launch_select(const struct nx_catalog *c, uint64_t id,
    uint64_t generation, const struct nx_launch_source *source,
    struct nx_launch_request *out)
{
    const struct nx_record *selected = NULL;
    unsigned i;
    if (!out) return NX_LAUNCH_INVALID;
    memset(out, 0, sizeof(*out));
    if (!c || !id || !valid_source(source) || c->count > NX_LIBRARY_MAX_RECORDS ||
        (c->count && !c->records) || !nx_utf8(c->source, sizeof(c->source)))
        return NX_LAUNCH_INVALID;
    if (generation != c->generation) return NX_LAUNCH_STALE;
    if (strcmp(c->source, source->source)) return NX_LAUNCH_SOURCE;
    for (i = 0; i < c->count; i++) if (c->records[i].id == id) {
        if (selected) return NX_LAUNCH_INVALID;
        selected = c->records + i;
    }
    if (!selected || selected->state != NX_DISCOVERED || selected->stable != 2 ||
        selected->probe_result != NX_ISO_OK) return NX_LAUNCH_UNAVAILABLE;
    if (!iso_path(selected->path) || !selected->size ||
        !nx_utf8(selected->game_id, sizeof(selected->game_id)) || !selected->game_id[0] ||
        !nx_utf8(selected->boot_path, sizeof(selected->boot_path)) || !selected->boot_path[0])
        return NX_LAUNCH_INVALID;
    out->version = 1;
    out->backend = NX_LAUNCH_NEUTRINO;
    out->record_id = id;
    out->generation = generation;
    out->size = selected->size;
    out->modified_token = selected->mtime_ns;
    out->volume = *source;
    memcpy(out->relative_path, selected->path, strlen(selected->path) + 1);
    memcpy(out->game_id, selected->game_id, strlen(selected->game_id) + 1);
    memcpy(out->boot_path, selected->boot_path, strlen(selected->boot_path) + 1);
    return NX_LAUNCH_OK;
}
struct find_file {
    const char *path;
    unsigned count;
    struct nx_exfat_file file;
};
static int find(void *context, const char *path, const struct nx_exfat_file *file)
{
    struct find_file *f = context;
    if (!strcmp(path, f->path)) { f->file = *file; f->count++; }
    return f->count > 1 ? NX_EX_BAD : NX_EX_OK;
}
struct iso_reader { struct nx_exfat *volume; const struct nx_exfat_file *file; };
static int file_read(void *context, uint64_t at, void *data, size_t bytes)
{
    struct iso_reader *r = context;
    return nx_exfat_read(r->volume, r->file, at, data, bytes) != NX_EX_OK;
}
static int valid_request(const struct nx_launch_request *r)
{
    return r && r->version == 1 && r->backend == NX_LAUNCH_NEUTRINO &&
        valid_source(&r->volume) && r->record_id && iso_path(r->relative_path) && r->size &&
        nx_utf8(r->game_id, sizeof(r->game_id)) && r->game_id[0] &&
        nx_utf8(r->boot_path, sizeof(r->boot_path)) && r->boot_path[0];
}
int nx_launch_resolve_volume(struct nx_exfat *volume,
    const struct nx_hybrid_layout *layout, const struct nx_launch_request *r)
{
    struct find_file before, after;
    struct nx_iso_info info;
    struct iso_reader file;
    struct nx_reader input;
    int result;
    if (!volume || !volume->input.read_at || !layout || !valid_request(r))
        return NX_LAUNCH_INVALID;
    if (volume->input.size != r->volume.disk_bytes || volume->offset != r->volume.exfat_offset ||
        layout->exfat_offset != volume->offset || layout->exfat_length != r->volume.exfat_bytes ||
        volume->serial != r->volume.serial || volume->length != r->volume.volume_bytes)
        return NX_LAUNCH_SOURCE;
    memset(&before, 0, sizeof(before)); before.path = r->relative_path;
    result = nx_exfat_walk_under(volume, r->relative_path, find, &before);
    if (result != NX_EX_OK) return NX_LAUNCH_IO;
    if (before.count != 1) return NX_LAUNCH_UNAVAILABLE;
    if (before.file.directory || before.file.length != r->size ||
        before.file.valid_length != before.file.length || before.file.modified_token != r->modified_token)
        return NX_LAUNCH_CHANGED;
    file.volume = volume; file.file = &before.file;
    input.context = &file; input.size = before.file.length; input.read_at = file_read;
    result = nx_iso_probe(&input, &info);
    if (result != NX_ISO_OK) return result == NX_ISO_IO ? NX_LAUNCH_IO : NX_LAUNCH_CHANGED;
    if (strcmp(info.game_id, r->game_id) || strcmp(info.boot_path, r->boot_path))
        return NX_LAUNCH_CHANGED;
    memset(&after, 0, sizeof(after)); after.path = r->relative_path;
    volume->cached_fat_sector = UINT32_MAX;
    result = nx_exfat_walk_under(volume, r->relative_path, find, &after);
    if (result != NX_EX_OK) return NX_LAUNCH_IO;
    if (after.count != 1 || after.file.cluster != before.file.cluster ||
        after.file.length != before.file.length || after.file.valid_length != before.file.valid_length ||
        after.file.modified_token != before.file.modified_token ||
        after.file.contiguous != before.file.contiguous) return NX_LAUNCH_CHANGED;
    return NX_LAUNCH_OK;
}
int nx_launch_resolve(const struct nx_reader *disk, const struct nx_launch_request *r)
{
    struct nx_hybrid_layout layout;
    struct nx_exfat volume;
    int result;
    if (!disk || !disk->read_at || !valid_request(r)) return NX_LAUNCH_INVALID;
    if (disk->size != r->volume.disk_bytes) return NX_LAUNCH_SOURCE;
    result = nx_hybrid_layout(disk, &layout);
    if (result != NX_LAYOUT_OK) return result == NX_LAYOUT_IO ? NX_LAUNCH_IO : NX_LAUNCH_SOURCE;
    if (layout.exfat_offset != r->volume.exfat_offset || layout.exfat_length != r->volume.exfat_bytes)
        return NX_LAUNCH_SOURCE;
    result = nx_exfat_open(&volume, disk, layout.exfat_offset, layout.exfat_length);
    if (result != NX_EX_OK) return result == NX_EX_IO ? NX_LAUNCH_IO : NX_LAUNCH_SOURCE;
    return nx_launch_resolve_volume(&volume, &layout, r);
}
const char *nx_launch_result_name(int result)
{
    static const char *names[] = {"ready-for-request", "invalid-request", "stale-catalog",
        "wrong-source", "unavailable", "changed-file", "read-error"};
    return result >= 0 && result <= NX_LAUNCH_IO ? names[result] : "unknown";
}
