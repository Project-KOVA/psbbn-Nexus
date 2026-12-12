/* Four-sample scaler adapted from ReNavi open-bn 5f6a7ed.
 * See licenses/ReNavi-open-bn-MIT.txt. Coordinates use sixteenths. */
#include <limits.h>

/* The four leading fields of the dashboard's ImageRGBA. */
struct image_view {
    unsigned width, height;
    unsigned char *image, *palette;
};

struct coordinate {
    unsigned first, fraction;
};

static struct coordinate locate(unsigned pos, unsigned source, unsigned target)
{
    /* The original multiplies in unsigned 32-bit arithmetic before dividing. */
    unsigned product = pos * source;
    unsigned remainder = product % target;
    struct coordinate result = {product / target, 0};
    if (remainder <= UINT_MAX / 16) {
        result.fraction = (remainder * 16) / target;
    } else {
        for (unsigned i = 0; i < 4; ++i) {
            unsigned carry = remainder >= target - remainder;
            remainder = remainder + remainder - (carry ? target : 0);
            result.fraction = result.fraction * 2 + carry;
        }
    }
    return result;
}

static const unsigned char *sample(const unsigned char *row, const unsigned char *palette, unsigned x)
{
    /* INDEX8 GetPixel uses the index as a byte offset into the palette. */
    return palette ? palette + row[x] : row + 4 * x;
}

int nx_scale_photo(const struct image_view *src, struct image_view *dst)
{
    enum { columns_per_tile = 64 };
    struct coordinate columns[columns_per_tile];
    unsigned bpp = src->palette ? 1 : 4;
    if (!dst->width || !dst->height)
        return 0;
    if (!src->width || !src->height || !src->image || !dst->image ||
        src->width > UINT_MAX / bpp / src->height ||
        dst->width > UINT_MAX / 4 / dst->height)
        return 16;

    for (unsigned start = 0; start < dst->width;) {
        unsigned count = dst->width - start;
        if (count > columns_per_tile)
            count = columns_per_tile;
        for (unsigned i = 0; i < count; ++i)
            columns[i] = locate(start + i, src->width, dst->width);

        for (unsigned y = 0; y < dst->height; ++y) {
            struct coordinate row = locate(y, src->height, dst->height);
            unsigned stride = bpp * src->width;
            const unsigned char *top = src->image + row.first * stride;
            const unsigned char *bottom = row.first + 1 < src->height ? top + stride : top;
            unsigned char *out = dst->image + 4 * (y * dst->width + start);
            for (unsigned i = 0; i < count; ++i, out += 4) {
                unsigned left = columns[i].first;
                unsigned right = left + 1 < src->width ? left + 1 : left;
                unsigned fx = columns[i].fraction, fy = row.fraction;
                unsigned w00 = (16 - fx) * (16 - fy), w01 = fx * (16 - fy);
                unsigned w10 = (16 - fx) * fy, w11 = fx * fy;
                const unsigned char *a = sample(top, src->palette, left);
                const unsigned char *b = sample(top, src->palette, right);
                const unsigned char *c = sample(bottom, src->palette, left);
                const unsigned char *d = sample(bottom, src->palette, right);
                for (unsigned ch = 0; ch < 4; ++ch)
                    out[ch] = ((a[ch] * w00) >> 8) + ((b[ch] * w01) >> 8)
                            + ((c[ch] * w10) >> 8) + ((d[ch] * w11) >> 8);
            }
        }
        start += count;
    }
    return 0;
}
