/* SPDX-License-Identifier: MIT
 * Independent reader for the title/boot fields used by OPL app discovery.
 */
#include "nexus_apps.h"
#include <string.h>

static unsigned char lower(unsigned char byte)
{
    return byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
}

static int segments(const char *path)
{
    const char *start = path;
    size_t size, n;
    for (n = 0; n < NX_APP_PATH_BYTES; ++n) {
        unsigned char byte = path[n];
        if (byte && (byte < 32 || byte > 126 || byte == ':' || byte == '\\'))
            return 0;
        if (!byte || byte == '/') {
            size = (size_t)(path + n - start);
            if (!size || (size == 1 && start[0] == '.') ||
                (size == 2 && start[0] == '.' && start[1] == '.'))
                return 0;
            start = path + n + 1;
        }
        if (!byte)
            return n >= 5 && path[n - 4] == '.' &&
                lower(path[n - 3]) == 'e' && lower(path[n - 2]) == 'l' &&
                lower(path[n - 1]) == 'f';
    }
    return 0;
}

int nx_app_relative_elf(const char *path)
{
    return path && segments(path);
}

int nx_app_native_path(const char *path)
{
    const char *directory, *slash;
    if (!path || strlen(path) >= NX_APP_PATH_BYTES)
        return 0;
    if (!strncmp(path, "ata0:/APPS/", 11))
        directory = path + 11;
    else if (!strncmp(path, "mc0:/", 5) || !strncmp(path, "mc1:/", 5))
        directory = path + 5;
    else
        return 0;
    if (!segments(directory) || !(slash = strchr(directory, '/')))
        return 0;
    if (path[0] == 'm' && !memchr(directory, '_', slash - directory))
        return 0;
    return 1;
}

static int title_valid(const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        unsigned byte = (unsigned char)s[i++], count, code, min;
        if (byte < 128) {
            if (byte < 32 || byte == 127)
                return 0;
            continue;
        }
        if (byte >= 0xc2 && byte <= 0xdf) {
            count = 1; code = byte & 31; min = 0x80;
        } else if (byte >= 0xe0 && byte <= 0xef) {
            count = 2; code = byte & 15; min = 0x800;
        } else if (byte >= 0xf0 && byte <= 0xf4) {
            count = 3; code = byte & 7; min = 0x10000;
        } else {
            return 0;
        }
        if (count > n - i)
            return 0;
        while (count--) {
            byte = (unsigned char)s[i++];
            if ((byte & 0xc0) != 0x80)
                return 0;
            code = (code << 6) | (byte & 63);
        }
        if (code < min || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ||
            code == 0xfffe || code == 0xffff)
            return 0;
    }
    return n != 0;
}

static const char *trim_left(const char *first, const char *last)
{
    while (first < last && (*first == ' ' || *first == '\t'))
        ++first;
    return first;
}

static const char *trim_right(const char *first, const char *last)
{
    while (last > first && (last[-1] == ' ' || last[-1] == '\t' || last[-1] == '\r'))
        --last;
    return last;
}

int nx_app_config(const char *data, size_t bytes, struct nx_app_config *out)
{
    struct nx_app_config config;
    const char *line, *end;
    if (!out || !data || !bytes || bytes > NX_APP_CONFIG_BYTES || memchr(data, 0, bytes))
        return 0;
    memset(&config, 0, sizeof(config));
    end = data + bytes;
    line = bytes >= 3 && !memcmp(data, "\xef\xbb\xbf", 3) ? data + 3 : data;
    while (line < end) {
        const char *last = memchr(line, '\n', end - line), *key, *equal, *value, *value_end;
        size_t key_size, size, capacity;
        char *field;
        if (!last)
            last = end;
        key = trim_left(line, last);
        line = last < end ? last + 1 : end;
        if (key == last || *key == '#' || *key == ';' || !(equal = memchr(key, '=', last - key)))
            continue;
        key_size = trim_right(key, equal) - key;
        value = trim_left(equal + 1, last);
        value_end = trim_right(value, last);
        size = value_end - value;
        if (key_size == 5 && !memcmp(key, "title", 5)) {
            field = config.title;
            capacity = sizeof(config.title);
            if (!title_valid(value, size))
                return 0;
        } else if (key_size == 4 && !memcmp(key, "boot", 4)) {
            field = config.boot;
            capacity = sizeof(config.boot);
        } else {
            continue;
        }
        if (field[0] || !size || size >= capacity)
            return 0;
        memcpy(field, value, size);
    }
    if (!config.title[0] || !nx_app_relative_elf(config.boot))
        return 0;
    *out = config;
    return 1;
}

uint32_t nx_app_key(const char *path)
{
    uint32_t value = 2166136261U;
    while (*path) {
        value ^= (unsigned char)*path++;
        value *= 16777619U;
    }
    return value;
}

static uint32_t u32(const unsigned char *s)
{
    return (uint32_t)s[0] | (uint32_t)s[1] << 8 | (uint32_t)s[2] << 16 | (uint32_t)s[3] << 24;
}

int nx_app_elf(nx_app_read read, void *context, uint32_t length)
{
    unsigned char header[52], segment[32];
    uint32_t offset, entry;
    unsigned count, i;
    int executable = 0;
    if (!read || length < sizeof(header) || read(context, 0, header, sizeof(header)) ||
        memcmp(header, "\177ELF\1\1\1", 7) || u32(header + 16) != 0x80002 ||
        u32(header + 20) != 1 || header[40] != 52 || header[41] || header[42] != 32 || header[43])
        return 0;
    entry = u32(header + 24);
    offset = u32(header + 28);
    count = header[44] | (unsigned)header[45] << 8;
    if ((entry & 3) || !count || count > 32 || offset < sizeof(header) ||
        offset > length || count * sizeof(segment) > length - offset)
        return 0;
    for (i = 0; i < count; ++i) {
        uint32_t at, address, file_bytes, memory_bytes;
        if (read(context, offset + i * sizeof(segment), segment, sizeof(segment)))
            return 0;
        if (u32(segment) != 1)
            continue;
        at = u32(segment + 4);
        address = u32(segment + 8);
        file_bytes = u32(segment + 16);
        memory_bytes = u32(segment + 20);
        if (at > length || file_bytes > length - at || file_bytes > memory_bytes ||
            address < 0x00100000 || address >= 0x02000000 || memory_bytes > 0x02000000 - address)
            return 0;
        if ((u32(segment + 24) & 1) && entry >= address && entry - address < file_bytes)
            executable = 1;
    }
    return executable;
}
