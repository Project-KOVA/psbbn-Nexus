/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_GUEST_BUDGET_H
#define NEXUS_GUEST_BUDGET_H
#include <stddef.h>
#define NX_GUEST_HEAP_LIMIT (2u*1024u*1024u)
#define NX_GUEST_STACK_LIMIT (256u*1024u)
void *nx_guest_malloc(size_t size);
void *nx_guest_calloc(size_t count,size_t size);
void nx_guest_free(void *pointer);
extern size_t nx_guest_heap_used,nx_guest_heap_peak;
#endif
