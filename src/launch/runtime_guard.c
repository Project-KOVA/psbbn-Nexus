/* SPDX-License-Identifier: MIT */
#include "nexus_runtime_guard.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int nx_runtime_read_file(const char *path, size_t limit, void **data, size_t *size)
{
    int fd, error = -EIO;
    off_t length;
    unsigned char *buffer = NULL;
    size_t done = 0;
    if (!data || !size) return -EINVAL;
    *data = NULL;
    *size = 0;
    if (!path || !*path || !limit) return -EINVAL;
    fd = open(path, O_RDONLY);
    if (fd < 0) return -ENOENT;
    length = lseek(fd, 0, SEEK_END);
    if (length <= 0 || (uint64_t)length > limit) { error = -EINVAL; goto finish; }
    if (lseek(fd, 0, SEEK_SET) != 0) goto finish;
    buffer = malloc((size_t)length);
    if (!buffer) { error = -ENOMEM; goto finish; }
    while (done < (size_t)length) {
        ssize_t got = read(fd, buffer + done, (size_t)length - done);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0 || (size_t)got > (size_t)length - done) goto finish;
        done += (size_t)got;
    }
    if (lseek(fd, 0, SEEK_END) != length) goto finish;
    error = 0;
finish:
    if (close(fd) < 0) error = -EIO;
    if (error) { free(buffer); return error; }
    *data = buffer;
    *size = (size_t)length;
    return 0;
}

static uint16_t u16(const unsigned char *p)
{ return (uint16_t)(p[0] | (uint16_t)p[1] << 8); }
static uint32_t u32(const unsigned char *p)
{ return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int span(size_t size, uint32_t offset, uint32_t bytes)
{ return offset <= size && bytes <= size - offset; }

int nx_runtime_elf(const void *data, size_t size, uint32_t start, uint32_t end)
{
    const unsigned char *b = data;
    uint32_t phoff, shoff, entry;
    unsigned phnum, shnum, loads = 0, entry_ok = 0;
    int ee = end != 0;
    if (!b || size < 52 || memcmp(b, "\177ELF\1\1\1", 7) ||
        u16(b+18) != 8 || u32(b+20) != 1 || u16(b+40) != 52 ||
        (ee ? (u16(b+16) != 2 || start >= end) :
              (u16(b+16) != 0xff80 && u16(b+16) != 0xff81))) return 0;
    phoff = u32(b+28); shoff = u32(b+32); entry = u32(b+24);
    phnum = u16(b+44); shnum = u16(b+48);
    /* These pinned cores/modules do not use extended ELF numbering. */
    if (!phnum || phnum > 32 || (phoff & 3) || phoff < 52 || u16(b+42) != 32 ||
        !span(size, phoff, phnum * 32) || (entry & 3) ||
        (shnum && (u16(b+46) != 40 || (shoff & 3) || shoff < 52 ||
                   !span(size, shoff, shnum * 40) || u16(b+50) >= shnum))) return 0;
    for (unsigned i = 0; i < phnum; ++i) {
        const unsigned char *p = b + phoff + i*32;
        uint32_t offset = u32(p+4), address = u32(p+8), filesz = u32(p+16);
        uint32_t memsz = u32(p+20), align = u32(p+28);
        if (!span(size, offset, filesz)) return 0;
        if (u32(p) != 1) continue;
        if (!memsz || filesz > memsz || memsz > UINT32_MAX - address ||
            (align > 1 && ((align & (align-1)) || (offset % align != address % align)))) return 0;
        if (ee && (address < start || address >= end || memsz > end - address)) return 0;
        if (!ee && (address > 2*1024*1024 || memsz > 2*1024*1024 - address)) return 0;
        ++loads;
        if ((u32(p+24) & 1) && entry >= address && entry - address < filesz) entry_ok = 1;
    }
    for (unsigned i = 0; i < shnum; ++i) {
        const unsigned char *s = b + shoff + i*40;
        if (u32(s+4) != 8 && !span(size, u32(s+16), u32(s+20))) return 0;
    }
    return loads == 1 && entry_ok;
}

void *nx_runtime_settings(void *data, size_t size, uint32_t magic, size_t required)
{
    unsigned char *b = data, *found = NULL;
    if (!b || required < 4 || size < 4) return NULL;
    for (size_t i = 0; i <= size - 4; i += 4) {
        if (u32(b+i) != magic) continue;
        if (found || required > size - i) return NULL;
        found = b+i;
    }
    return found;
}
