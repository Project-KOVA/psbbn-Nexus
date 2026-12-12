/* Adapted from ReNavi open-bn c0ebfd7. See licenses/ReNavi-open-bn-MIT.txt. */
#include <limits.h>
#include <stddef.h>

/* View beginning at thImageDecoder::m_width in the pinned O32 dashboard. */
struct image_fields {
    int width, height, request_width, request_height, src_width, src_height;
    const void *image, *palette;
    int reserved[7];
    int mode;
};

struct span {
    const unsigned char *data;
    unsigned length;
};

_Static_assert(offsetof(struct image_fields, mode) == 0x284 - 0x248, "decoder layout");
_Static_assert(sizeof(struct span) == 8, "O32 iovec layout");

extern int nx_writev(int fd, struct span *buffers, unsigned count);
extern void nx_cache_yield(unsigned seconds);

static int write_all(int fd, struct span *buffers, unsigned count)
{
    while (count) {
        int written = nx_writev(fd, buffers, count);
        if (written <= 0)
            return -1;
        unsigned consumed = (unsigned)written;
        while (count && consumed >= buffers->length) {
            consumed -= buffers->length;
            ++buffers;
            --count;
        }
        if (consumed) {
            if (!count)
                return -1;
            buffers->data += consumed;
            buffers->length -= consumed;
        }
    }
    return 0;
}

int nx_write_cache(int fd, const struct image_fields *fields, const unsigned char *magic,
                   const unsigned char *pixels)
{
    struct span buffers[6] = {
        {magic, 5}, {(const void *)&fields->width, 8},
        {(const void *)&fields->src_width, 8}, {(const void *)&fields->mode, 4}
    };
    unsigned count = 4;
    unsigned header = 25;
    unsigned bpp = 0;
    switch (fields->mode) {
    case 0: bpp = 4; break;
    case 1: bpp = 3; break;
    case 19:
        bpp = 1;
        if (!fields->palette)
            return -1;
        buffers[count++] = (struct span){fields->palette, 1024};
        header += 1024;
        break;
    }
    unsigned remaining = 0;
    if (bpp) {
        if (fields->width < 0 || fields->height < 0 ||
            (fields->height && (!fields->width || !pixels ||
             (unsigned)fields->width > (INT_MAX - header) / bpp / (unsigned)fields->height)))
            return -1;
        remaining = (unsigned)fields->width * (unsigned)fields->height * bpp;
    }
    int total = (int)(header + remaining);
    for (;;) {
        unsigned slice = remaining > 128 * 1024 ? 128 * 1024 : remaining;
        if (slice)
            buffers[count++] = (struct span){pixels, slice};
        if (write_all(fd, buffers, count) < 0)
            return -1;
        remaining -= slice;
        if (!remaining)
            return total;
        pixels += slice;
        count = 0;
        nx_cache_yield(0);
    }
}
