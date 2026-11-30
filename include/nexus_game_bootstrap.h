/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_GAME_BOOTSTRAP_H
#define NEXUS_GAME_BOOTSTRAP_H
#include <stddef.h>
#include <stdint.h>

/* Bound by the original OSDMenu 254-byte argument / 512-byte CNF limits. */
enum { NX_GAME_PARTITION_BYTES = 33, NX_GAME_ISO_BYTES = 240,
       NX_GAME_ID_BYTES = 12, NX_GAME_STOCK_ARGC = 5,
       NX_GAME_MEDIA_CD = 0x12, NX_GAME_MEDIA_DVD = 0x14 };

/* Classify the first component without changing the path used to open the ISO. */
static inline unsigned nx_game_path_media(const char *path)
{
    if ((path[0] == 'C' || path[0] == 'c') &&
        (path[1] == 'D' || path[1] == 'd') && path[2] == '/')
        return NX_GAME_MEDIA_CD;
    if ((path[0] == 'D' || path[0] == 'd') &&
        (path[1] == 'V' || path[1] == 'v') &&
        (path[2] == 'D' || path[2] == 'd') && path[3] == '/')
        return NX_GAME_MEDIA_DVD;
    return 0;
}

struct nx_game_target {
    uint64_t bytes;
    unsigned media, usb;
    uint64_t volume_offset, volume_bytes, modified_token;
    uint32_t volume_serial;
    char partition[NX_GAME_PARTITION_BYTES];
    char iso[NX_GAME_ISO_BYTES];
    char game_id[NX_GAME_ID_BYTES];
};
/* Metadata argv: executable, NXG1:ID:BYTES:C|D, cwd, bsd, bsdfs, dvd.
 * The stock dashboard may insert one existing settings token after argv[0].
 * No operation runs until the entire request has passed validation. */
int nx_game_args(int argc, char *const argv[], struct nx_game_target *target,
                 char *stock[NX_GAME_STOCK_ARGC], const char **settings);
int nx_game_iso_size(const struct nx_game_target *target, const char *path, int64_t actual);
int nx_game_id(const struct nx_game_target *target, const char *actual);
int nx_game_handoff(const char *token, struct nx_game_target *target, char settings[7]);

/* Native binding, shared by the Neutrino and OPL branches. */
int nx_game_native_prepare(int argc, char *argv[], char *stock[5], const char **settings);
unsigned nx_game_native_media(void);
const char *nx_game_native_id(void);
const char *nx_game_native_boot(void);
int nx_game_native_probe(int fd);
int nx_game_native_open(const char *path);
#endif
