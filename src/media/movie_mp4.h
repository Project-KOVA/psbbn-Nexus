/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_MOVIE_MP4_H
#define NEXUS_MOVIE_MP4_H

#include "nexus_catalog.h"

/* Samples and planes are borrowed until the callback returns, in presentation
 * order within each track. Timestamps use the common movie timeline (us). */
struct nx_movie_output {
    void *context;
    int (*video)(void *, int64_t, int, int, const uint8_t *const [3], const int [3]);
    int (*pcm)(void *, int64_t, int, int, const int16_t *, int);
    int (*stopped)(void *);
};

/* Returns 0 at EOF, 1 on cancellation, or a negative error. The source can
 * be an exFAT cursor. The decoder never opens a filename or a device. */
int nx_movie_mp4_play(const struct nx_reader *source, const struct nx_movie_output *output);

#endif
