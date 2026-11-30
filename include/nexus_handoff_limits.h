/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_HANDOFF_LIMITS_H
#define NEXUS_HANDOFF_LIMITS_H
#include <stddef.h>
#include <stdint.h>
enum { NX_WAIT_OK = 0, NX_WAIT_EXPIRED = -1, NX_WAIT_FAILED = -2 };
int nx_handoff_wait(int (*poll)(void *), uint32_t (*ticks)(void *), void *context,
                    uint32_t budget, unsigned max_polls);
/* Both functions leave the cursor unchanged when a reservation fails. */
int nx_handoff_reserve(size_t *cursor, size_t bytes, size_t align, size_t capacity);
int nx_handoff_region(uintptr_t base, size_t bytes, size_t checksum_bytes);
#endif
