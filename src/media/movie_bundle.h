/* SPDX-License-Identifier: MIT */
#ifndef NX_MOVIE_BUNDLE_H
#define NX_MOVIE_BUNDLE_H
/* The signed UI reads its thumbnail here. Playback resolves the exFAT path. */
#define NX_MOVIE_EXFAT_SAMPLE "Movies/Motion.mp4"
#define NX_MOVIE_DIR "/opt0/bn/nexus/movies"
#define NX_MOVIE_ALBUM_URI "file:" NX_MOVIE_DIR
#define NX_MOVIE_SAMPLE_URI NX_MOVIE_ALBUM_URI "/Motion.psm"
#define NX_MOVIE_SAMPLE_SLOT (~0u)
#define NX_MOVIE_SCAN_FLAG 0x80000000u
#define NX_MOVIE_PSM_LIMIT 0x7fffffffU
#define NX_MOVIE_PSM_HEADER_BYTES 66768u
#define NX_MOVIE_CATALOG "/opt1/database/sqlite/movie.db"
#define NX_MOVIE_ENTRIES "/opt1/database/sqlite/nexus-movies"
#define NX_MOVIE_ENTRY_URI "file:" NX_MOVIE_ENTRIES
#include <stddef.h>
#include <stdint.h>
struct nx_reader;
int nx_movie_duration(const struct nx_reader *reader);
struct nx_movie_record {
    char magic[4];
    uint32_t serial;
    uint64_t bytes, modified;
    uint32_t crc;
    char path[192];
};
#define NX_MOVIE_RECORD_BYTES (offsetof(struct nx_movie_record,path)+sizeof(((struct nx_movie_record *)0)->path))
#endif
