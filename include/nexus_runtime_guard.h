/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_RUNTIME_GUARD_H
#define NEXUS_RUNTIME_GUARD_H
#include <stddef.h>
#include <stdint.h>

/* Ownership transfers only after the complete read, size recheck and close. */
int nx_runtime_read_file(const char *path, size_t limit, void **data, size_t *size);

/* ELF32 little-endian MIPS bounds. EE payloads must fit the supplied interval;
 * IOP payloads use zero for both bounds and must be relocatable IRX files. */
int nx_runtime_elf(const void *data, size_t size, uint32_t start, uint32_t end);

/* One aligned marker with the entire settings object present in the file. */
void *nx_runtime_settings(void *data, size_t size, uint32_t magic, size_t required);
#endif
