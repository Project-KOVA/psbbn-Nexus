/* SPDX-License-Identifier: MIT */
/* Share the v08 child's exit-status decoding and its existing state address. */
#include "refresh_async.c"

static cell *cells(void *amx, int offset)
{
    cell *value = 0;
    if (guest_call(0x78b530, amx, offset, (address)&value, 0)) return 0;
    return value;
}

static unsigned character(const cell *value, unsigned i)
{
    return value[0] > 255 ? (value[i/4] >> (24 - 8*(i%4))) & 255 : value[i];
}

static int matches(const cell *value, const char *text)
{
    if (!value) return 0;
    for (unsigned i = 0; ; i++) {
        if (character(value, i) != (unsigned char)text[i]) return 0;
        if (!text[i]) return 1;
    }
}

int refresh_status(void *amx, const int *args)
{
    int result = guest_call(0xa1bb48, amx, (address)args, 0, 0);
    if (!result || args[0] != 16 || args[4] < 8) return result;
    cell *value = cells(amx, args[3]);
    if ((!matches(value, "NXSTAT6") && !matches(value, "NXSTAT7")) ||
        !matches(cells(amx, args[2]), "subgroup")) return result;

    if (refresh.pid) poll_refresh();
    if (refresh.page < REFRESHING
#ifdef NX_MMCE_WRITE_RESULTS
        || refresh.page >= 17
#endif
    ) {
        unsigned digit = '0' + refresh.page;
        if (value[0] > 255) value[1] = (value[1] & ~0xff00u) | (digit << 8);
        else value[6] = digit;
    }
    return result;
}
