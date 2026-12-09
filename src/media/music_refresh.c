/* SPDX-License-Identifier: MIT. Explicit import from the internal exFAT HDD. */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "nexus_mmce_internal.h"
#include "music_map.h"
#include "music_tags.h"
#include "mp3_stream.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "sqlite.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define REFRESH_PREFIX NXMP3_MANAGED_ROOT "R"
#define HISTORY_LIMIT 4096
#define MUSIC_DIR "/opt2/MusicCh/contents/NEXUS_MP3"
#define MUSIC_STATUS "/opt0/bn/script/nexus-music-status.xml"
#define MUSIC_TEMPLATE "/opt0/bn/script/nexus-music-template.xml"

static const char *catalog_dir = NXMP3_CATALOG_DIR, *music_dir = MUSIC_DIR;
static const char *disk_path = NX_MMCE_INTERNAL_PATH;
static char map_path[1024], pending_path[1024], database[1024], lock_path[1024];
static char checkpoint[1024], catalog_copy[1024], damaged[1024], damaged_journal[1024], journal[1024];
static const char pending_marker[] = "NXM1\n";
static const char catalog_header[] = "** This file contains an SQLite 2.1 database **";
static const char *const schema =
    "CREATE TABLE NexusMusicTrack (path TEXT PRIMARY KEY, folder TEXT, album INTEGER, track INTEGER,"
    " serial TEXT, bytes INTEGER, modified TEXT, crc TEXT, pcm INTEGER, title TEXT, albumname TEXT,"
    " artist TEXT, active INTEGER, seen INTEGER);";

struct observed_track {
    char path[768], serial[9], modified[17], crc[9];
    unsigned bytes;
    int album, track, pcm;
    struct nxmp3_tags tags;
};

struct scan {
    sqlite *db;
    int fd;
    unsigned count, skipped, changed, previously_active;
    int has_schema;
    struct observed_track tracks[NXMP3_MAX_RECORDS];
    struct nx_exfat volume;
    struct nx_exfat_cursor cursor;
    unsigned position;
    int io_error;
    nxmp3_stream stream;
};

static int query(sqlite *db, const char *sql)
{
    char *error = NULL;
    int result = sqlite_exec(db, sql, NULL, NULL, &error);
    if (error) {
        fprintf(stderr, "Music database: %s\n", error);
        sqlite_freemem(error);
    }
    return result;
}

static int number(void *out, int count, char **value, char **columns)
{
    (void)columns;
    if (count != 1) return 1;
    *(int *)out = value[0] ? atoi(value[0]) : 0;
    return 0;
}

static int sync_dir(const char *dir)
{
    int fd = open(dir, O_RDONLY | O_DIRECTORY), result;
    if (fd < 0) return -1;
    result = fsync(fd);
    if (close(fd)) result = -1;
    return result;
}

static int publish(const char *path, const char *dir, const void *data, size_t size)
{
    char temp[1050];
    size_t done = 0;
    int fd, result = -1;
    if (snprintf(temp, sizeof(temp), "%s.tmp", path) >= (int)sizeof(temp)) return -1;
    fd = open(temp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_NONBLOCK, 0644);
    if (fd < 0) return -1;
    while (done < size) {
        ssize_t n = write(fd, (const char *)data + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += (size_t)n;
    }
    if (done == size) result = fsync(fd);
    if (close(fd)) result = -1;
    if (!result && (rename(temp, path) || sync_dir(dir))) result = -1;
    if (result) unlink(temp);
    return result;
}

enum catalog_result { CATALOG_OK, CATALOG_ERROR, CATALOG_DAMAGED };

static int checked_page(void *out, int count, char **values, char **columns)
{
    int *rows = out;
    (void)columns;
    if (count != 1 || !values[0] || strcmp(values[0], "ok")) return 1;
    ++*rows;
    return 0;
}

/* SQLite 2 can fault inside sqlite_open on a torn catalog. Only the child
 * touches unchecked SQLite pages. An I/O or lock failure is inconclusive. */
static int check_catalog(const char *path)
{
    char found[sizeof(catalog_header)];
    struct stat st;
    char *error = NULL;
    sqlite *db;
    int integrity = 0, layout = 0, fd, rc;
    ssize_t size;
    if (lstat(path, &st)) return errno == ENOENT ? CATALOG_DAMAGED : CATALOG_ERROR;
    if (!S_ISREG(st.st_mode)) return CATALOG_ERROR;
    if (st.st_size < 1024 || st.st_size % 1024) return CATALOG_DAMAGED;
    fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return CATALOG_ERROR;
    do { size = read(fd, found, sizeof(found)); } while (size < 0 && errno == EINTR);
    close(fd);
    if (size < 0) return CATALOG_ERROR;
    if (size != sizeof(found) || memcmp(found, catalog_header, sizeof(found))) return CATALOG_DAMAGED;
    db = sqlite_open(path, 0600, &error);
    if (!db) {
        rc = error && !strcmp(error, sqlite_error_string(SQLITE_CORRUPT)) ? CATALOG_DAMAGED : CATALOG_ERROR;
        fprintf(stderr, "Music catalog open failed: %s\n", error ? error : "no SQLite error reported");
        sqlite_freemem(error);
        return rc;
    }
    rc = sqlite_exec(db, "PRAGMA integrity_check", checked_page, &integrity, NULL);
    if (!rc && integrity == 2)
        rc = sqlite_exec(db, "SELECT count(*) FROM sqlite_master WHERE type='table' AND name='SCEI_Jukebox'",
                         number, &layout, NULL);
    sqlite_close(db);
    if (rc || integrity != 2 || layout != 1)
        fprintf(stderr, "Music catalog check failed: SQLite status %d, integrity rows %d, schema rows %d\n",
                rc, integrity, layout);
    if (rc == SQLITE_CORRUPT || rc == SQLITE_ABORT || (!rc && (integrity != 2 || layout != 1)))
        return CATALOG_DAMAGED;
    return rc ? CATALOG_ERROR : CATALOG_OK;
}

static int absent(const char *path)
{
    struct stat st;
    return lstat(path, &st) && errno == ENOENT;
}

static ssize_t read_catalog(int fd, void *buffer, size_t length)
{
    ssize_t bytes;
    do { bytes = read(fd, buffer, length); } while (bytes < 0 && errno == EINTR);
    return bytes;
}

/* The checkpoint is checked before publication and only ever replaced by
 * rename. Compare bytes under SQLite 2's whole-file read lock. Timestamps
 * alone cannot detect changes within a single legacy ext2 clock tick. */
static int checkpoint_matches(void)
{
    struct flock read_lock = {0};
    struct stat live_info, saved_info;
    char live[8192], saved[8192];
    off_t remaining;
    int db_fd, saved_fd = -1, equal = 0;

    if (!absent(pending_path) || !absent(journal)) return 0;
    db_fd = open(database, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (db_fd < 0) return 0;
    read_lock.l_type = F_RDLCK;
    read_lock.l_whence = SEEK_SET;
    if (fstat(db_fd, &live_info) || !S_ISREG(live_info.st_mode) ||
        live_info.st_size < 1024 || live_info.st_size % 1024 ||
        fcntl(db_fd, F_SETLK, &read_lock) || !absent(journal)) goto done;
    saved_fd = open(checkpoint, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (saved_fd < 0 || fstat(saved_fd, &saved_info) || !S_ISREG(saved_info.st_mode) ||
        live_info.st_size != saved_info.st_size ||
        (live_info.st_dev == saved_info.st_dev && live_info.st_ino == saved_info.st_ino)) goto done;
    if (read_catalog(db_fd, live, sizeof(catalog_header)) != sizeof(catalog_header) ||
        read_catalog(saved_fd, saved, sizeof(catalog_header)) != sizeof(catalog_header) ||
        memcmp(live, catalog_header, sizeof(catalog_header)) ||
        memcmp(live, saved, sizeof(catalog_header))) goto done;
    remaining = live_info.st_size - sizeof(catalog_header);
    while (remaining) {
        size_t length = remaining < (off_t)sizeof(live) ? (size_t)remaining : sizeof(live);
        if (read_catalog(db_fd, live, length) != (ssize_t)length ||
            read_catalog(saved_fd, saved, length) != (ssize_t)length ||
            memcmp(live, saved, length)) goto done;
        remaining -= (off_t)length;
    }
    equal = 1;
done:
    if (saved_fd >= 0) close(saved_fd);
    close(db_fd);
    return equal;
}

static int copy_catalog(const char *source, const char *dest)
{
    char buffer[4096];
    struct stat st;
    int fd = open(source, O_RDONLY | O_NOFOLLOW | O_NONBLOCK), out = -1, rc = -1;
    if (fd < 0) return -1;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || (unlink(dest) && errno != ENOENT)) goto done;
    out = open(dest, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
    if (out < 0) goto done;
    for (;;) {
        ssize_t size = read(fd, buffer, sizeof(buffer)), done = 0;
        if (size < 0 && errno == EINTR) continue;
        if (size < 0) break;
        if (!size) {
            rc = fsync(out);
            break;
        }
        while (done < size) {
            ssize_t written = write(out, buffer + done, size - done);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) goto done;
            done += written;
        }
    }
done:
    if (out >= 0 && close(out)) rc = -1;
    close(fd);
    return rc;
}

/* While the parent holds SQLite's transaction lock, use a different process
 * to copy the file. Closing a raw descriptor in the parent drops its locks. */
static int catalog_child(const char *source, int copy)
{
    const struct rlimit no_core = {0, 0};
    int status;
    pid_t waited, child = fork();
    if (!child) {
        setrlimit(RLIMIT_CORE, &no_core);
        alarm(60);
        if (copy && copy_catalog(source, catalog_copy)) _exit(CATALOG_ERROR);
        _exit(check_catalog(copy ? catalog_copy : source));
    }
    if (child < 0) return CATALOG_ERROR;
    do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
    if (waited != child) return CATALOG_ERROR;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) {
        int signal = WTERMSIG(status);
        fprintf(stderr, "Music catalog check process stopped with signal %d\n", signal);
        if (signal == SIGSEGV || signal == SIGBUS) return CATALOG_DAMAGED;
    }
    return CATALOG_ERROR;
}

/* The caller holds a SQLite read transaction over the live catalog. */
static int checkpoint_locked(void)
{
    if (catalog_child(database, 1) != CATALOG_OK) return -1;
    /* The legacy ext2 fsync does not cover allocation bitmaps. Persist the
     * allocated copy before making it the checkpoint, then sync the rename. */
    sync();
    if (rename(catalog_copy, checkpoint) || sync_dir(catalog_dir)) return -1;
    sync();
    return 0;
}

static int save_checkpoint(sqlite *db)
{
    int rc;
    if (query(db, "BEGIN")) return -1;
    rc = checkpoint_locked();
    if (query(db, "ROLLBACK")) return -1;
    return rc;
}

static int preserve_corruption(const char *path, const char *saved, int remove)
{
    struct stat st;
    if (lstat(path, &st)) return errno == ENOENT ? 0 : -1;
    if (!S_ISREG(st.st_mode)) return -1;
    if (link(path, saved) && (errno != EEXIST || lstat(saved, &st) || !S_ISREG(st.st_mode))) return -1;
    return sync_dir(catalog_dir) || (remove && unlink(path));
}

static int restore_checkpoint(void)
{
    if (catalog_child(checkpoint, 1) != CATALOG_OK) return -1;
    sync();
    if (publish(pending_path, catalog_dir, pending_marker, sizeof(pending_marker) - 1) ||
        preserve_corruption(database, damaged, 0) || preserve_corruption(journal, damaged_journal, 1) ||
        sync_dir(catalog_dir) || rename(catalog_copy, database) || sync_dir(catalog_dir)) return -1;
    sync();
    return 0;
}

static int read_disk(void *ctx, uint64_t offset, void *out, size_t size)
{
    struct scan *scan = ctx;
    size_t done = 0;
    while (done < size) {
        ssize_t n = pread64(scan->fd, (char *)out + done, size - done, (off64_t)(offset + done));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static int track_read_at(void *ctx, unsigned offset, void *data, unsigned length)
{
    struct scan *scan = ctx;
    int result = nx_exfat_cursor_read(&scan->volume, &scan->cursor, offset, data, length);
    if (result) scan->io_error = result;
    return result;
}

/* The stream callback ABI identifies a single synchronous track by fd. */
static struct scan *probing;
static unsigned char decode_buffer[16384];
static int decode_read(int fd, void *data, unsigned count)
{
    unsigned left = (unsigned)probing->cursor.file.length - probing->position;
    (void)fd;
    if (count > left) count = left;
    if (count && track_read_at(probing, probing->position, data, count)) return -1;
    probing->position += count;
    return (int)count;
}

static int decode_seek(int fd, int offset, int whence)
{
    (void)fd;
    if (whence || offset < 0 || (unsigned)offset > probing->cursor.file.length) return -1;
    probing->position = (unsigned)offset;
    return offset;
}

static int decode_length(struct scan *scan)
{
    const nxmp3_io io = {decode_read, decode_seek, NULL};
    int n, total = 0;
    probing = scan;
    scan->position = 0;
    nxmp3_reset(&scan->stream, &io, scan->fd);
    while ((n = nxmp3_read(&scan->stream, decode_buffer, sizeof(decode_buffer))) > 0) total += n;
    return n < 0 ? 0 : total;
}

/* Count complete, supported frames from sequential HDD reads. The original
 * decoder resolves resynchronization, free-format frames and trailing tags. */
static int track_length(struct scan *scan, const unsigned char *prefix)
{
    static unsigned char block[65536];
    unsigned size = (unsigned)scan->cursor.file.length, offset = 0, pos = 0, end = 0;
    int reservoir = 0, total = 0;
    if (size >= 10 && !memcmp(prefix, "ID3", 3)) {
        if ((prefix[6] | prefix[7] | prefix[8] | prefix[9]) & 128) goto fallback;
        offset = 10u + ((unsigned)prefix[6] << 21) + ((unsigned)prefix[7] << 14) +
                 ((unsigned)prefix[8] << 7) + prefix[9];
        if (prefix[3] == 4 && (prefix[5] & 16)) offset += 10;
        if (offset > size || offset > 16u*1024*1024) goto fallback;
    }
    while (pos < end || offset < size) {
        int bytes, samples;
        /* At 44.1 kHz a supported non-free-format frame is below 2 KiB. */
        if (end - pos < 2048 && offset < size) {
            unsigned read_size;
            memmove(block, block + pos, end - pos);
            end -= pos;
            pos = 0;
            read_size = sizeof(block) - end;
            if (read_size > size - offset) read_size = size - offset;
            if (track_read_at(scan, offset, block + end, read_size)) return 0;
            end += read_size;
            offset += read_size;
        }
        samples = nxmp3_probe_frame(block + pos, end - pos, &reservoir, &bytes);
        if (!samples || total > NXMP3_MAX_PCM - 4*samples) goto fallback;
        pos += bytes;
        total += 4*samples;
    }
    return total;
fallback:
    nx_exfat_cursor_init(&scan->cursor, &scan->cursor.file);
    return decode_length(scan);
}

struct saved_track {
    int album, track, active;
    char serial[9], modified[17], crc[9];
    unsigned bytes;
};

static int saved_track(void *ctx, int count, char **v, char **columns)
{
    struct saved_track *saved = ctx;
    (void)columns;
    if (count != 7 || !v[0] || !v[1] || !v[2] || !v[3] || !v[4] || !v[5] || !v[6] ||
        strlen(v[2]) != 8 || strlen(v[3]) != 16 || strlen(v[4]) != 8) return 1;
    saved->album = atoi(v[0]);
    saved->track = atoi(v[1]);
    if (saved->album <= 0 || saved->album > HISTORY_LIMIT || saved->track < 1 || saved->track > 99) return 1;
    strcpy(saved->serial, v[2]);
    strcpy(saved->modified, v[3]);
    strcpy(saved->crc, v[4]);
    saved->bytes = (unsigned)strtoul(v[5], NULL, 10);
    saved->active = atoi(v[6]) == 1;
    return 0;
}

static int mp3_extension(const char *path)
{
    size_t bytes = strlen(path);
    return bytes > 4 && !strcasecmp(path + bytes - 4, ".mp3");
}

static void fallback_text(char *out, const char *source, size_t bytes)
{
    if (bytes >= NXMP3_TAG_BYTES) {
        bytes = NXMP3_TAG_BYTES - 1;
        while (bytes && ((unsigned char)source[bytes] & 0xc0) == 0x80) --bytes;
    }
    memcpy(out, source, bytes);
    out[bytes] = 0;
}

static int find_slot(sqlite *db, const char *folder, int *album, int *track)
{
    int rows = 0;
    if (sqlite_exec(db, "SELECT count(*) FROM NexusMusicTrack", number, &rows, NULL) || rows >= HISTORY_LIMIT)
        return -1;
    if (sqlite_exec_printf(db, "SELECT max(album) FROM NexusMusicTrack WHERE folder='%q'",
                           number, album, NULL, folder)) return -1;
    if (*album && sqlite_exec_printf(db, "SELECT max(track) FROM NexusMusicTrack WHERE album=%d",
                                     number, track, NULL, *album)) return -1;
    if (!*album || *track == 99) {
        if (sqlite_exec(db, "SELECT max(album) FROM NexusMusicTrack", number, album, NULL)) return -1;
        ++*album;
        *track = 0;
    }
    ++*track;
    return 0;
}

static int visit(void *ctx, const char *path, const struct nx_exfat_file *file)
{
    struct scan *scan = ctx;
    struct saved_track saved;
    struct observed_track observed;
    unsigned char prefix[4096];
    unsigned bytes;
    if (file->directory || !mp3_extension(path)) return NX_EX_OK;
    if (strlen(path) >= sizeof(observed.path) || !file->length || file->length > NXMP3_MAX_FILE ||
        file->length != file->valid_length) goto skipped;
    nx_exfat_cursor_init(&scan->cursor, file);
    scan->io_error = 0;
    bytes = file->length < sizeof(prefix) ? (unsigned)file->length : sizeof(prefix);
    if (track_read_at(scan, 0, prefix, bytes)) return scan->io_error;
    memset(&observed, 0, sizeof(observed));
    strcpy(observed.path, path);
    observed.bytes = (unsigned)file->length;
    snprintf(observed.serial, sizeof(observed.serial), "%08x", scan->volume.serial);
    snprintf(observed.modified, sizeof(observed.modified), "%016llx", (unsigned long long)file->modified_token);
    snprintf(observed.crc, sizeof(observed.crc), "%08x", nxmp3_crc(~0u, prefix, bytes) ^ ~0u);
    memset(&saved, 0, sizeof(saved));
    if (scan->has_schema && sqlite_exec_printf(scan->db, "SELECT album,track,serial,modified,crc,bytes,coalesce(active,0) FROM NexusMusicTrack WHERE path='%q'",
                           saved_track, &saved, NULL, path)) return NX_EX_BAD;
    observed.album = saved.album;
    observed.track = saved.track;
    if (!saved.album || file->length != saved.bytes || strcmp(saved.serial, observed.serial) ||
        strcmp(saved.modified, observed.modified) || strcmp(saved.crc, observed.crc)) {
        observed.pcm = track_length(scan, prefix);
        if (scan->io_error) return scan->io_error;
        if (!observed.pcm) goto skipped;
        nx_exfat_cursor_init(&scan->cursor, file);
        if (nxmp3_read_tags(scan, track_read_at, observed.bytes, &observed.tags)) {
            if (scan->io_error) return scan->io_error;
            goto skipped;
        }
        ++scan->changed;
    }
    if (scan->count == NXMP3_MAX_RECORDS) return NX_EX_LIMIT;
    scan->tracks[scan->count++] = observed;
    if (saved.active) ++scan->previously_active;
    return NX_EX_OK;
skipped:
    ++scan->skipped;
    return NX_EX_OK;
}

static int apply_tracks(struct scan *scan)
{
    unsigned i;
    if (query(scan->db, "UPDATE NexusMusicTrack SET seen=0 WHERE seen<>0")) return -1;
    for (i = 0; i < scan->count; ++i) {
        struct observed_track *row = &scan->tracks[i];
        const char *path = row->path, *name, *parent;
        char folder[sizeof(row->path)];
        if (!row->pcm) {
            if (sqlite_exec_printf(scan->db, "UPDATE NexusMusicTrack SET seen=1 WHERE path='%q'", NULL, NULL, NULL, path)) return -1;
            continue;
        }
        name = strrchr(path, '/') + 1;
        memcpy(folder, path, (size_t)(name - path - 1));
        folder[name - path - 1] = 0;
        parent = strrchr(folder, '/');
        parent = parent ? parent + 1 : folder;
        if (!row->tags.title[0]) fallback_text(row->tags.title, name, strlen(name) - 4);
        if (!row->tags.album[0]) fallback_text(row->tags.album, parent, strlen(parent));
        if (!row->tags.artist[0]) strcpy(row->tags.artist, "Unknown Artist");
        if (!row->album && find_slot(scan->db, folder, &row->album, &row->track)) return -1;
        if (sqlite_exec_printf(scan->db,
                "INSERT OR REPLACE INTO NexusMusicTrack VALUES('%q','%q',%d,%d,'%s',%d,'%s','%s',%d,'%q','%q','%q',"
                "(SELECT active FROM NexusMusicTrack WHERE path='%q'),1)", NULL, NULL, NULL,
                path, folder, row->album, row->track, row->serial, (int)row->bytes, row->modified, row->crc,
                row->pcm, row->tags.title, row->tags.album, row->tags.artist, path)) return -1;
    }
    return 0;
}

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

struct manifest {
    unsigned count;
    unsigned char data[24 + NXMP3_MAX_RECORDS * NXMP3_MAP_RECORD];
};

static int encode_record(void *ctx, int count, char **v, char **columns)
{
    struct manifest *manifest = ctx;
    unsigned char *row;
    uint64_t modified;
    nxmp3_record checked;
    unsigned i, length;
    (void)columns;
    if (count != 8 || manifest->count == NXMP3_MAX_RECORDS) return 1;
    for (i = 0; i < (unsigned)count; ++i) if (!v[i]) return 1;
    length = (unsigned)strlen(v[7]);
    if (length >= sizeof(checked.path)) return 1;
    modified = strtoull(v[6], NULL, 16);
    row = manifest->data + 24 + manifest->count * NXMP3_MAP_RECORD;
    put32(row, (uint32_t)atoi(v[0]));
    put32(row + 4, (uint32_t)atoi(v[1]));
    put32(row + 8, 1);
    put32(row + 12, (uint32_t)atoi(v[2]));
    put32(row + 16, (uint32_t)atoi(v[3]));
    put32(row + 20, (uint32_t)strtoul(v[4], NULL, 16));
    put32(row + 24, (uint32_t)strtoul(v[5], NULL, 16));
    put32(row + 32, (uint32_t)modified);
    put32(row + 36, (uint32_t)(modified >> 32));
    put32(row + 40, length);
    memcpy(row + 48, v[7], length);
    if (nxmp3_record_decode(row, &checked)) return 1;
    ++manifest->count;
    return 0;
}

static struct manifest *snapshot(sqlite *db)
{
    struct manifest *manifest = calloc(1, sizeof(*manifest));
    unsigned bytes;
    if (!manifest) return NULL;
    if (sqlite_exec(db, "SELECT album,track,bytes,pcm,crc,serial,modified,path FROM NexusMusicTrack"
                        " WHERE active=1 ORDER BY album,track", encode_record, manifest, NULL)) {
        free(manifest);
        return NULL;
    }
    bytes = manifest->count * NXMP3_MAP_RECORD;
    memcpy(manifest->data, "NXMP3M02", 8);
    put32(manifest->data + 8, manifest->count);
    put32(manifest->data + 12, NXMP3_MAP_RECORD);
    put32(manifest->data + 16, nxmp3_crc(~0u, manifest->data + 24, bytes) ^ ~0u);
    return manifest;
}

static int directory(const char *path)
{
    struct stat st;
    return (mkdir(path, 0755) && errno != EEXIST) || lstat(path, &st) || !S_ISDIR(st.st_mode);
}

static int prepare_album(void *ctx, int count, char **v, char **columns)
{
    char dir[1024], bitrate[1040];
    static const char zero[4] = {0};
    struct stat st;
    int album;
    (void)ctx;
    (void)columns;
    if (count != 1 || !v[0]) return 1;
    album = atoi(v[0]);
    if (album <= 0 || album > HISTORY_LIMIT ||
        snprintf(dir, sizeof(dir), "%s/R%08x", music_dir, (unsigned)album) >= (int)sizeof(dir) ||
        directory(dir)) return 1;
    snprintf(bitrate, sizeof(bitrate), "%s/bitrate", dir);
    if (!lstat(bitrate, &st)) return !S_ISREG(st.st_mode) || st.st_size != (int)sizeof(zero);
    /* The stock album reader expects a zero bitrate stub. VFAT is separate
     * from the database and always receives this idempotent metadata first. */
    return errno != ENOENT || publish(bitrate, dir, zero, sizeof(zero));
}

static int matches_map(const struct manifest *manifest)
{
    unsigned char buffer[4096];
    unsigned offset = 0, bytes = 24 + manifest->count * NXMP3_MAP_RECORD;
    struct stat st;
    int fd = open(map_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return 0;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size == (off_t)bytes) {
        while (offset < bytes) {
            unsigned length = bytes - offset < sizeof(buffer) ? bytes - offset : sizeof(buffer);
            ssize_t got = read(fd, buffer, length);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0 || memcmp(buffer, manifest->data + offset, (size_t)got)) break;
            offset += (unsigned)got;
        }
    }
    close(fd);
    return offset == bytes;
}

/* The marker blocks playback until the map reflects the catalog transaction. */
static int finish_publish(const struct manifest *manifest)
{
    unsigned bytes = 24 + manifest->count * NXMP3_MAP_RECORD;
    if (!matches_map(manifest) && publish(map_path, catalog_dir, manifest->data, bytes)) return -1;
    sync();
    return unlink(pending_path) || sync_dir(catalog_dir);
}

static int recover(sqlite *db, int boot)
{
    struct manifest *manifest;
    struct stat st;
    int pending, has_schema = 0, result = -1;
    pending = lstat(pending_path, &st) == 0;
    if ((pending && !S_ISREG(st.st_mode)) || (!pending && errno != ENOENT)) return -1;
    if (!pending && !boot) return 0;
    if (sqlite_exec(db, "SELECT count(*) FROM sqlite_master WHERE type='table' AND name='NexusMusicTrack'",
                    number, &has_schema, NULL)) return -1;
    /* A checkpoint from before the first import has only stock Music rows. */
    if (!has_schema) {
        if (!pending) return 0;
        if ((unlink(map_path) && errno != ENOENT) || unlink(pending_path)) return -1;
        return sync_dir(catalog_dir);
    }
    manifest = snapshot(db);
    if (!manifest) return -1;
    if (!pending && matches_map(manifest)) result = 0;
    else if ((pending || !publish(pending_path, catalog_dir, pending_marker, sizeof(pending_marker) - 1)) &&
             (!manifest->count || (!directory(music_dir) && !sqlite_exec(db,
                 "SELECT DISTINCT album FROM NexusMusicTrack WHERE active=1", prepare_album, NULL, NULL))))
        result = finish_publish(manifest);
    free(manifest);
    return result;
}

static int rebuild_rows(sqlite *db)
{
    int base = 0;
    char date[32] = "2026-01-01 00:00:00";
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", tm);
    if (sqlite_exec(db, "SELECT max(album_no) FROM SCEI_Jukebox WHERE format=-1 AND url NOT GLOB '"
                    REFRESH_PREFIX "[0-9a-f]*'", number, &base, NULL) ||
        base < 0 || base > 2147480000 - HISTORY_LIMIT) return -1;
    if (query(db, "CREATE TEMP TABLE NexusMusicRows(url TEXT, album INTEGER, track INTEGER, albumname TEXT,"
                  " title TEXT, artist TEXT, pcm INTEGER, format INTEGER);"
                  "INSERT INTO NexusMusicRows SELECT nx_album(album)||'/track'||nx_track(track)||'.mp3',album,track,"
                  "albumname,title,artist,pcm,0 FROM NexusMusicTrack WHERE active=1;"
                  "CREATE TEMP TABLE NexusMusicAlbums(album INTEGER, track INTEGER, pcm INTEGER);"
                  "INSERT INTO NexusMusicAlbums SELECT album,min(track),sum(pcm) FROM NexusMusicTrack WHERE active=1 GROUP BY album;"
                  "INSERT INTO NexusMusicRows SELECT nx_album(t.album),t.album,1,t.albumname,'Unknown title',t.artist,a.pcm,-1 "
                  "FROM NexusMusicTrack t JOIN NexusMusicAlbums a ON t.album=a.album AND t.track=a.track WHERE t.active=1;"))
        return -1;
    return sqlite_exec_printf(db,
        "CREATE TEMP TABLE NexusMusicPlay(url TEXT,playtimes INTEGER,checkouttimes INTEGER,importdate TEXT,lastplaydate TEXT);"
        "INSERT INTO NexusMusicPlay SELECT url,playtimes,checkouttimes,importdate,lastplaydate FROM SCEI_Jukebox "
        "WHERE format IN (-1,0) AND url GLOB '" REFRESH_PREFIX "[0-9a-f]*';"
        "DELETE FROM SCEI_Jukebox WHERE format IN (-1,0) AND url GLOB '" REFRESH_PREFIX "[0-9a-f]*';"
        "INSERT INTO SCEI_Jukebox(version,url,trackno,discid,albumname,albumname2,songname,songname2,artistname,artistname2,"
        "length,datasize,playtimes,checkouttimes,importdate,lastplaydate,format,usagerule,album_no) "
        "SELECT 1,r.url,r.track,CASE WHEN r.format=-1 THEN '20261130' ELSE NULL END,r.albumname,'',r.title,'',r.artist,'',"
        "nx_duration(r.pcm),CASE WHEN r.pcm>2147483647 THEN 2147483647 ELSE r.pcm END,"
        "coalesce(p.playtimes,0),coalesce(p.checkouttimes,0),coalesce(p.importdate,'%s'),p.lastplaydate,"
        "r.format,CASE WHEN r.format=0 THEN '/opt0/bn/openmg/ripping.tur' ELSE NULL END,"
        "CASE WHEN r.format=-1 THEN %d+r.album ELSE NULL END FROM NexusMusicRows r LEFT JOIN NexusMusicPlay p ON r.url=p.url;",
        NULL, NULL, NULL, date, base);
}

static void sql_album(sqlite_func *ctx, int argc, const char **v)
{
    char path[sizeof(REFRESH_PREFIX) + 8];
    (void)argc;
    snprintf(path, sizeof(path), REFRESH_PREFIX "%08x", (unsigned)atoi(v[0]));
    sqlite_set_result_string(ctx, path, -1);
}

static void sql_track(sqlite_func *ctx, int argc, const char **v)
{
    char track[12];
    (void)argc;
    snprintf(track, sizeof(track), "%02d", atoi(v[0]));
    sqlite_set_result_string(ctx, track, -1);
}

static void sql_duration(sqlite_func *ctx, int argc, const char **v)
{
    char duration[24];
    unsigned second = (unsigned)(strtoull(v[0], NULL, 10) / (44100 * 4));
    (void)argc;
    snprintf(duration, sizeof(duration), "%02u:%02u:%02u", second / 3600, second / 60 % 60, second % 60);
    sqlite_set_result_string(ctx, duration, -1);
}

static int open_volume(struct scan *scan)
{
    struct nx_reader reader;
    struct nx_hybrid_layout layout;
    unsigned long long bytes = 0;
    scan->fd = open64(disk_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (scan->fd < 0) return -1;
#ifdef NX_MUSIC_HOST_TEST
    {
        struct stat64 st;
        if (fstat64(scan->fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0) return -1;
        bytes = (unsigned long long)st.st_size;
    }
#else
    {
        struct nx_linux_metadata meta;
        if (nx_linux_fstat64_metadata(scan->fd, &meta) || !S_ISBLK(meta.mode) || meta.rdevice != NX_MMCE_INTERNAL_RDEV ||
            nx_linux_block_capacity(scan->fd, &bytes)) return -1;
    }
#endif
    reader.context = scan;
    reader.size = bytes;
    reader.read_at = read_disk;
    return nx_hybrid_layout(&reader, &layout) ||
           nx_exfat_open(&scan->volume, &reader, layout.exfat_offset, layout.exfat_length) || !scan->volume.serial;
}

#define NX_REFRESH_WORKER
#include "nexus_refresh.h"
static int refresh(sqlite *db, unsigned *added, unsigned *removed, unsigned *skipped, int *published)
{
    struct scan *scan = calloc(1, sizeof(*scan));
    struct manifest *manifest = NULL;
    struct stat map_stat;
    int active = 0, result = -1;
    if (!scan) return -1;
    scan->db = db;
    scan->fd = -1;
    refresh_event(NX_REFRESH_PROGRESS,15,0,0);
    if (open_volume(scan) || query(db, "BEGIN") ||
        sqlite_exec(db, "SELECT count(*) FROM sqlite_master WHERE type='table' AND name='NexusMusicTrack'",
                    number, &scan->has_schema, NULL) ||
        (scan->has_schema && sqlite_exec(db, "SELECT count(*) FROM NexusMusicTrack WHERE active=1", number, &active, NULL)) ||
        nx_exfat_walk_under(&scan->volume, "Music", visit, scan) || scan->previously_active > (unsigned)active)
        goto done;
    *added = scan->count - scan->previously_active;
    *removed = (unsigned)active - scan->previously_active;
    *skipped = scan->skipped;
    refresh_event(NX_REFRESH_PROGRESS,65,0,0);
    if (scan->has_schema && !*added && !*removed && !scan->changed &&
        !lstat(map_path, &map_stat) && S_ISREG(map_stat.st_mode) &&
        map_stat.st_size == (off_t)(24 + scan->count * NXMP3_MAP_RECORD)) {
        result = 0;
        goto done;
    }
    if (checkpoint_locked() || (!scan->has_schema && query(db, schema)) || apply_tracks(scan) ||
        query(db, "UPDATE NexusMusicTrack SET active=seen WHERE active IS NULL OR active<>seen") ||
        (scan->count && (directory(music_dir) || sqlite_exec(db,
            "SELECT DISTINCT album FROM NexusMusicTrack WHERE active=1", prepare_album, NULL, NULL))) ||
        sqlite_create_function(db, "nx_album", 1, sql_album, NULL) ||
        sqlite_create_function(db, "nx_track", 1, sql_track, NULL) ||
        sqlite_create_function(db, "nx_duration", 1, sql_duration, NULL) || rebuild_rows(db)) goto done;
    manifest = snapshot(db);
    if (!manifest || publish(pending_path, catalog_dir, pending_marker, sizeof(pending_marker) - 1) || query(db, "COMMIT")) goto done;
    result = finish_publish(manifest);
    *published = !result;
done:
    if (scan->fd >= 0) close(scan->fd);
    /* Closing the handle in main rolls back a transaction still in progress. */
    free(manifest);
    free(scan);
    return result;
}

static int report(unsigned added, unsigned removed, unsigned skipped)
{
    static char page[131072];
    const char placeholder[] = "NEXUS_MUSIC_RESULT";
    char result[96], *label;
    size_t bytes, before, length;
    FILE *in = fopen(MUSIC_TEMPLATE, "rb");
    if (!in) return -1;
    bytes = fread(page, 1, sizeof(page) - sizeof(result), in);
    if (ferror(in) || !feof(in)) bytes = 0;
    fclose(in);
    page[bytes] = 0;
    label = strstr(page, placeholder);
    if (!label || strstr(label + sizeof(placeholder) - 1, placeholder)) return -1;
    before = (size_t)(label - page);
    length = (size_t)snprintf(result, sizeof(result), "%u added, %u removed, %u skipped", added, removed, skipped);
    memmove(label + length, label + sizeof(placeholder) - 1, bytes - before - sizeof(placeholder) + 1);
    memcpy(label, result, length);
    return publish(MUSIC_STATUS, "/opt0/bn/script", page, bytes + length - sizeof(placeholder) + 1);
}

int main(int argc, char **argv)
{
    sqlite *db = NULL;
    struct stat st;
    unsigned added = 0, removed = 0, skipped = 0;
    int lock, result = 1, run_refresh, boot, published = 0, restored = 0, reused = 0;
#ifdef NX_MUSIC_HOST_TEST
    if (argc != 5) return 2;
    catalog_dir = argv[2];
    music_dir = argv[3];
    disk_path = argv[4];
#else
    if (argc != 2) return 2;
#endif
    refresh_ui = !strcmp(argv[1], "refresh-ui");
    run_refresh = refresh_ui || !strcmp(argv[1], "refresh");
    boot = !strcmp(argv[1], "boot");
    if (!run_refresh && !boot && strcmp(argv[1], "recover")) return 2;
#define CATALOG_PATH(out, leaf) (snprintf(out, sizeof(out), "%s/" leaf, catalog_dir) >= (int)sizeof(out))
    if (CATALOG_PATH(map_path, "nexus-music.nxm") || CATALOG_PATH(pending_path, "nexus-music.pending") ||
        CATALOG_PATH(database, "music.db") || CATALOG_PATH(lock_path, "nexus-music.lock") ||
        CATALOG_PATH(checkpoint, "music.db.nexus-checkpoint") || CATALOG_PATH(catalog_copy, "music.db.nexus-copy") ||
        CATALOG_PATH(damaged, "music.db.nexus-damaged") || CATALOG_PATH(journal, "music.db-journal") ||
        CATALOG_PATH(damaged_journal, "music.db.nexus-damaged-journal")) return 2;
#undef CATALOG_PATH
    lock = open(lock_path, O_RDWR | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (lock < 0) return 1;
    if (flock(lock, LOCK_EX | LOCK_NB)) goto done;
    if (boot) reused = checkpoint_matches();
    if (boot && !reused) {
        int health = catalog_child(database, 0);
        if (health == CATALOG_DAMAGED) {
            if (restore_checkpoint()) goto done;
            restored = 1;
        } else if (health != CATALOG_OK) goto done;
    }
    if (lstat(database, &st) || !S_ISREG(st.st_mode)) goto done;
    db = sqlite_open(database, 0600, NULL);
    if (!db) goto done;
    sqlite_busy_timeout(db, 1000);
    if (recover(db, boot)) goto done;
    if (boot && !restored && !reused && save_checkpoint(db)) goto done;
    if (run_refresh && (refresh(db, &added, &removed, &skipped, &published) ||
                       (published && save_checkpoint(db)))) goto done;
    if (restored) fprintf(stderr, "Music catalog restored from checkpoint\n");
    if (reused) fprintf(stderr, "Music catalog checkpoint reused\n");
    result = 0;
done:
    if (db) sqlite_close(db);
    if (!result && refresh_ui) {
        refresh_event(NX_REFRESH_MUSIC,added,removed,skipped);
    } else if (!result && run_refresh) {
#ifndef NX_MUSIC_HOST_TEST
        /* The dashboard falls back to Collection if only the status page fails. */
        if (report(added, removed, skipped)) result = 3;
#else
        (void)report;
        printf("%u added, %u removed, %u skipped\n", added, removed, skipped);
#endif
    }
    close(lock);
    return result;
}
