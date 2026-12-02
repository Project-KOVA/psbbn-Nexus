/* SPDX-License-Identifier: MIT */
/* Compiled alongside the pinned, read-only MMCEMAN directory operations. */
#include "nexus_mmce_browse.h"
extern s64 mmcedrv_lseek64(int fd, s64 offset, int whence);
extern int mmcedrv_read(int fd, int bytes, void *buf);
static int browse_initialized, browse_poisoned;
static iomanX_iop_file_t browse_directory;
static unsigned int browse_cursor;
static iox_dirent_t browse_entry;
static unsigned char browse_data[2048] __attribute__((aligned(64)));

static int valid_path(const char *path, int directory)
{
    unsigned int n = 0, start = 1, i;
    while (n < 255 && path[n]) ++n;
    if (!n || n >= 255 || path[0] != '/') return 0;
    if (n == 1) return directory;
    for (i = 1; i <= n; ++i) {
        if (path[i] == '/' || !path[i]) {
            unsigned int len = i - start;
            if (!len || (len == 1 && path[start] == '.') ||
                (len == 2 && path[start] == '.' && path[start+1] == '.')) return 0;
            if (start == 1 && !((len == 2 && (path[1]|32) == 'c' && (path[2]|32) == 'd') ||
                (len == 3 && (path[1]|32) == 'd' && (path[2]|32) == 'v' && (path[3]|32) == 'd'))) return 0;
            start = i + 1;
        } else if ((unsigned char)path[i] < 32 || path[i] == ':' || path[i] == '\\') return 0;
    }
    return directory || (n > 4 && path[n-4] == '.' && (path[n-3]|32) == 'i' &&
                         (path[n-2]|32) == 's' && (path[n-1]|32) == 'o');
}

static int browse_card(const struct nx_mmce_browse *q, struct nx_mmce_browse *r, int unit)
{
    iomanX_iop_file_t file;
    int result, fd;
    if (unit < 0 || unit > 1 || browse_poisoned) return -EIO;
    if (!browse_initialized) {
        mmce_fs_init(NULL);
        browse_initialized = 1;
    }
    switch (q->operation) {
    case NX_MMCE_DIR_OPEN:
        if (!valid_path(q->path, 1)) return -EINVAL;
        if (browse_directory.privdata && mmce_fs_dclose(&browse_directory) < 0) goto failed_close;
        memset(&browse_directory, 0, sizeof(browse_directory));
        browse_directory.unit = unit;
        if (mmce_fs_dopen(&browse_directory, q->path) < 0) {
            browse_directory.privdata = NULL;
            return -EIO;
        }
        if (!++browse_cursor) ++browse_cursor;
        r->cursor = browse_cursor;
        return 0;
    case NX_MMCE_DIR_NEXT:
    case NX_MMCE_DIR_CLOSE:
        if (!browse_directory.privdata || !q->cursor || q->cursor != browse_cursor) return -EINVAL;
        if (q->operation == NX_MMCE_DIR_CLOSE) {
            if (mmce_fs_dclose(&browse_directory) < 0) goto failed_close;
            browse_directory.privdata = NULL;
            return 0;
        }
        memset(&browse_entry, 0, sizeof(browse_entry));
        result = mmce_fs_dread(&browse_directory, &browse_entry);
        if (result <= 0) return result;
        if (browse_entry.name[255]) return -EIO;
        memcpy(r->path, browse_entry.name, sizeof(r->path));
        r->size_lo = browse_entry.stat.size; r->size_hi = browse_entry.stat.hisize;
        r->mode = browse_entry.stat.mode;
        memcpy(r->modified, browse_entry.stat.mtime, sizeof(r->modified));
        return 1;
    case NX_MMCE_PREAD:
        if (!valid_path(q->path, 0) || !q->count || q->count > sizeof(browse_data) ||
            q->offset_hi > 0x7fffffffU) return -EINVAL;
        memset(&file, 0, sizeof(file));
        file.unit = unit;
        if (mmce_fs_open(&file, q->path, 1, 0) < 0) return -EIO;
        fd = *(int *)file.privdata;
        {
            s64 offset = ((s64)q->offset_hi << 32) | q->offset_lo;
            result = -EIO;
            if (mmcedrv_lseek64(fd, offset, 0) == offset &&
                mmcedrv_read(fd, q->count, browse_data) == (int)q->count) {
                memcpy(r->data, browse_data, q->count);
                result = q->count;
            }
        }
        if (mmce_fs_close(&file) < 0) goto failed_close;
        return result;
    default:
        return -EINVAL;
    }
failed_close:
    browse_poisoned = 1;
    return -EIO;
}
