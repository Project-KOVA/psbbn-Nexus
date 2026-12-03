/* SPDX-License-Identifier: MIT
 * Process-local adapter for the pinned MMCE discovery worker's ioctl import.
 * Finish a directory transaction before the worker starts opening game ISOs.
 */
#include "nexus_mmce_browse.h"
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>

struct entry {
    struct entry *next;
    unsigned int size_lo, size_hi, mode;
    unsigned char modified[8];
    char name[];
};
static struct entry *first;
static unsigned directory_cursor;
static int directory_fd = -1;
static char last_iso[256];

#ifndef NX_SCAN_IO_TEST
static int transfer(int fd, unsigned long request, void *arg)
{
    return syscall(SYS_ioctl, fd, request, arg);
}
static void checkpoint(const char *stage, const char *path)
{
    int saved = errno;
    char buf[512] = {0};
    int fd = open("/opt0/bn/nexus/library/card-stage.log", O_WRONLY);
    if (fd >= 0) {
        snprintf(buf, sizeof(buf), "%s %s\n", stage, path);
        if (write(fd, buf, sizeof(buf)) == sizeof(buf)) fsync(fd);
        close(fd);
    }
    errno = saved;
}
#else
static int transfer(int, unsigned long, void *);
static void checkpoint(const char *, const char *);
#endif

void nx_card_worker_loaded(void) { checkpoint("Discovery worker loaded", ""); }

static void discard(void)
{
    while (first) {
        struct entry *next = first->next;
        free(first);
        first = next;
    }
    directory_fd = -1;
    directory_cursor = 0;
}

static int snapshot(int fd, struct nx_mmce_browse *open_request)
{
    struct nx_mmce_browse q;
    struct entry **tail = &first;
    unsigned count = 0;
    int error = 0, result;
    char path[sizeof(q.path)];
    memcpy(path, open_request->path, sizeof(path));
    path[sizeof(path)-1] = 0;
    checkpoint("Opening directory",path);
    result = transfer(fd,NX_MMCE_IOCTL,open_request);
    if (result < 0 || open_request->result < 0) return result;
    directory_cursor = open_request->cursor;
    directory_fd = fd;
    checkpoint("Reading directory",path);
    for (;;) {
        size_t len;
        struct entry *e;
        memset(&q,0,sizeof(q));
        q.abi = NX_MMCE_ABI; q.operation = NX_MMCE_DIR_NEXT; q.cursor = directory_cursor;
        if (transfer(fd,NX_MMCE_IOCTL,&q) < 0) { error = errno; break; }
        if (q.result <= 0) { error = -q.result; break; }
        if (!memchr(q.path,0,sizeof(q.path))) { error = EIO; break; }
        if (++count > 65536) { error = EOVERFLOW; break; }
        len = strlen(q.path)+1;
        e = malloc(sizeof(*e)+len);
        if (!e) { error = ENOMEM; break; }
        e->next = NULL; e->size_lo = q.size_lo; e->size_hi = q.size_hi; e->mode = q.mode;
        memcpy(e->modified,q.modified,sizeof(e->modified));
        memcpy(e->name,q.path,len);
        *tail = e; tail = &e->next;
    }
    memset(&q,0,sizeof(q));
    q.abi = NX_MMCE_ABI; q.operation = NX_MMCE_DIR_CLOSE; q.cursor = directory_cursor;
    if (transfer(fd,NX_MMCE_IOCTL,&q) < 0) { if (!error) error = errno; }
    else if (q.result < 0 && !error) error = -q.result;
    if (error) {
        discard();
        /* No partial listing reaches the catalog, including on close failure. */
        open_request->result = -error;
    } else checkpoint("Directory closed",path);
    return 0;
}

int ioctl(int fd, unsigned long request, void *arg)
{
    struct nx_mmce_browse *q = arg;
    struct entry *e;
    if (request != NX_MMCE_IOCTL || !q || q->abi != NX_MMCE_ABI)
        return transfer(fd,request,arg);
    if (q->operation == NX_MMCE_PREAD) {
        if (strncmp(last_iso,q->path,sizeof(last_iso))) {
            memcpy(last_iso,q->path,sizeof(last_iso));
            last_iso[sizeof(last_iso)-1] = 0;
            checkpoint("Reading ISO",last_iso);
        }
        return transfer(fd,request,arg);
    }
    if (q->operation == NX_MMCE_DIR_OPEN && directory_fd < 0) return snapshot(fd,q);
    if (fd != directory_fd || !directory_cursor || q->cursor != directory_cursor) {
        q->result = -EINVAL; return 0;
    }
    if (q->operation == NX_MMCE_DIR_CLOSE) { discard(); q->result = 0; return 0; }
    if (q->operation != NX_MMCE_DIR_NEXT) { q->result = -EINVAL; return 0; }
    e = first;
    q->result = e != NULL;
    if (e) {
        q->size_lo = e->size_lo; q->size_hi = e->size_hi; q->mode = e->mode;
        memcpy(q->modified,e->modified,sizeof(q->modified));
        strcpy(q->path,e->name);
        first = e->next;
        free(e);
    }
    return 0;
}
