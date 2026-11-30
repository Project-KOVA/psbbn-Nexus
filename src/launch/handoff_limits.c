/* SPDX-License-Identifier: MIT */
#include "nexus_handoff_limits.h"

int nx_handoff_wait(int (*poll)(void *), uint32_t (*ticks)(void *), void *context,
                    uint32_t budget, unsigned max_polls)
{
    if (!poll || !ticks || !budget || budget >= UINT32_C(0x80000000) || !max_polls)
        return NX_WAIT_FAILED;
    uint32_t start = ticks(context);
    for (unsigned i = 0; i < max_polls; ++i) {
        int ready = poll(context);
        if (ready > 0) return NX_WAIT_OK;
        if (ready < 0) return NX_WAIT_FAILED;
        if ((uint32_t)(ticks(context) - start) >= budget) return NX_WAIT_EXPIRED;
    }
    return NX_WAIT_EXPIRED;
}

int nx_handoff_reserve(size_t *cursor, size_t bytes, size_t align, size_t capacity)
{
    if (!cursor || !align || (align & (align-1)) || *cursor > capacity || bytes > capacity - *cursor)
        return -1;
    size_t end = *cursor + bytes, pad = (align - (end & (align-1))) & (align-1);
    if (pad > capacity - end) return -1;
    *cursor = end + pad;
    return 0;
}

int nx_handoff_region(uintptr_t base, size_t bytes, size_t checksum_bytes)
{
    /* This candidate supports the existing cleared lower-EE reservation.
     * High-memory layouts need a separate verified heap/stack reservation. */
    return base >= 0x95000 && base < 0x100000 && !(base & 15) &&
           bytes <= 0x100000 - base && checksum_bytes <= 0x100000 - base;
}
