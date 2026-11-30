/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_APPS_H
#define NEXUS_APPS_H

#include <stddef.h>
#include <stdint.h>

/* The stock dashboard handoff can carry up to 176 bytes before encryption. */
#define NX_APP_PATH_BYTES 168
#define NX_APP_TITLE_BYTES 96
#define NX_APP_CONFIG_BYTES 4096
#define NX_APP_TOKEN_PREFIX "NXA1|"

struct nx_app_config {
    char title[NX_APP_TITLE_BYTES];
    char boot[NX_APP_PATH_BYTES];
};

int nx_app_config(const char *data, size_t bytes, struct nx_app_config *out);
int nx_app_relative_elf(const char *path);
int nx_app_native_path(const char *path);
uint32_t nx_app_key(const char *path);
typedef int (*nx_app_read)(void *context, uint32_t offset, void *out, size_t bytes);
int nx_app_elf(nx_app_read read, void *context, uint32_t length);

#endif
