/* SPDX-License-Identifier: MIT */
#include "nexus_guest_budget.h"
#include <stdlib.h>
#include <string.h>
union allocation_header { size_t size;long double alignment;void *pointer; };
size_t nx_guest_heap_used,nx_guest_heap_peak;
void *nx_guest_malloc(size_t size)
{
    union allocation_header *header;
    if(size>NX_GUEST_HEAP_LIMIT-nx_guest_heap_used)return NULL;
    header=malloc(sizeof(*header)+size);if(!header)return NULL;
    header->size=size;nx_guest_heap_used+=size;
    if(nx_guest_heap_peak<nx_guest_heap_used)nx_guest_heap_peak=nx_guest_heap_used;
    return header+1;
}
void *nx_guest_calloc(size_t count,size_t size)
{
    void *pointer;
    if(count&&size>NX_GUEST_HEAP_LIMIT/count)return NULL;
    size*=count;pointer=nx_guest_malloc(size);
    if(pointer)memset(pointer,0,size);
    return pointer;
}
void nx_guest_free(void *pointer)
{
    union allocation_header *header;
    if(!pointer)return;
    header=(union allocation_header *)pointer-1;nx_guest_heap_used-=header->size;free(header);
}
