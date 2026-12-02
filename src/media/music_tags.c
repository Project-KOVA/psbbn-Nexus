/* SPDX-License-Identifier: MIT */
#include "music_tags.h"
#include <string.h>

static unsigned tag_size(const unsigned char *data, int sync)
{
    unsigned i, value = 0;
    for (i = 0; i < 4; ++i) {
        if (sync && (data[i] & 128)) return 0xffffffffu;
        value = (value << (sync ? 7 : 8)) | data[i];
    }
    return value;
}

static unsigned unit(const unsigned char *data, int little)
{
    return little ? data[0] | data[1] << 8 : data[0] << 8 | data[1];
}

static void tag_text(char *text, const unsigned char *data, unsigned left)
{
    unsigned encoding, used = 0, value, bytes, i;
    int little = 0;
    if (!left) return;
    encoding = *data++;
    --left;
    if (encoding == 1) {
        if (left < 2 || (unit(data, 0) != 0xfeff && unit(data, 0) != 0xfffe)) return;
        little = unit(data, 0) == 0xfffe;
        data += 2;
        left -= 2;
    }
    while (left) {
        if (encoding == 1 || encoding == 2) {
            if (left < 2) break;
            value = unit(data, little);
            data += 2;
            left -= 2;
            if (value >= 0xd800 && value <= 0xdfff) {
                unsigned low;
                if (value >= 0xdc00 || left < 2) break;
                low = unit(data, little);
                if (low < 0xdc00 || low > 0xdfff) break;
                value = 0x10000 + ((value - 0xd800) << 10) + low - 0xdc00;
                data += 2;
                left -= 2;
            }
        } else if (encoding == 0) {
            value = *data++;
            --left;
        } else if (encoding == 3) {
            unsigned first = *data++;
            --left;
            if (first < 128) value = first;
            else {
                if (first < 0xc2 || first > 0xf4) break;
                bytes = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
                if (bytes > left) break;
                value = first & (127 >> (bytes + 1));
                for (i = 0; i < bytes && (data[i] & 0xc0) == 0x80; ++i)
                    value = (value << 6) | (data[i] & 63);
                if (i != bytes || (bytes == 2 && value < 0x800) ||
                    (bytes == 3 && (value < 0x10000 || value > 0x10ffff)) ||
                    (value >= 0xd800 && value <= 0xdfff)) break;
                data += bytes;
                left -= bytes;
            }
        } else break;
        if (!value) break;
        if (value < 32 || value == 127) continue;
        if (!used && value == ' ') continue;
        bytes = value < 128 ? 1 : value < 0x800 ? 2 : value < 0x10000 ? 3 : 4;
        if (bytes >= NXMP3_TAG_BYTES - used) break;
        if (bytes == 1) text[used] = (char)value;
        else {
            for (i = bytes - 1; i; --i) {
                text[used + i] = (char)(0x80 | (value & 63));
                value >>= 6;
            }
            text[used] = (char)((0xff << (8 - bytes)) | value);
        }
        used += bytes;
    }
    while (used && text[used - 1] == ' ') --used;
    text[used] = 0;
}

int nxmp3_read_tags(void *ctx, int (*read_at)(void *, unsigned, void *, unsigned),
                    unsigned size, struct nxmp3_tags *tags)
{
    unsigned char header[10], frame[10], data[1024];
    unsigned end, at = 10, count = 0;
    memset(tags, 0, sizeof(*tags));
    if (size < 10) return 0;
    if (read_at(ctx, 0, header, sizeof(header))) return -1;
    if (memcmp(header, "ID3", 3) || (header[3] != 3 && header[3] != 4) || (header[5] & 0xc0)) return 0;
    end = tag_size(header + 6, 1);
    if (end > size - at || end > 16u * 1024 * 1024) return 0;
    end += at;
    while (end - at >= sizeof(frame) && count++ < 512) {
        char *text = NULL;
        unsigned length, read_length;
        if (read_at(ctx, at, frame, sizeof(frame))) return -1;
        at += sizeof(frame);
        length = tag_size(frame + 4, header[3] == 4);
        if (!length || length > end - at) break;
        if (!memcmp(frame, "TIT2", 4)) text = tags->title;
        if (!memcmp(frame, "TALB", 4)) text = tags->album;
        if (!memcmp(frame, "TPE1", 4)) text = tags->artist;
        if (text && !frame[9]) {
            read_length = length < sizeof(data) ? length : sizeof(data);
            if (read_at(ctx, at, data, read_length)) return -1;
            tag_text(text, data, read_length);
        }
        at += length;
    }
    return 0;
}
