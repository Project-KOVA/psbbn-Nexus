/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_MUSIC_TAGS_H
#define NEXUS_MUSIC_TAGS_H

#define NXMP3_TAG_BYTES 241
struct nxmp3_tags {
    char title[NXMP3_TAG_BYTES], album[NXMP3_TAG_BYTES], artist[NXMP3_TAG_BYTES];
};

int nxmp3_read_tags(void *context, int (*read_at)(void *, unsigned, void *, unsigned),
                    unsigned size, struct nxmp3_tags *tags);
#endif
