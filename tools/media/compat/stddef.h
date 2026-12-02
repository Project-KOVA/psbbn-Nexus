/* Minimal freestanding o32 types for the pinned 32-bit Sony compiler. */
#ifndef NEXUS_MP3_STDDEF_H
#define NEXUS_MP3_STDDEF_H
typedef unsigned int size_t;
typedef signed int ptrdiff_t;
#define NULL ((void *)0)
#define offsetof(t,m) ((size_t)&((t *)0)->m)
#endif
