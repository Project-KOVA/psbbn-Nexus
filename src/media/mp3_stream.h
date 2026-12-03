#ifndef NEXUS_MP3_STREAM_H
#define NEXUS_MP3_STREAM_H
#include "minimp3.h"

/* Source callbacks use byte offsets and return -1 on failure. One owner per
 * stream; the player adapter serializes the stock file/play worker threads. */
typedef struct {
    int (*read)(int fd, void *data, unsigned int bytes);
    int (*seek)(int fd, int offset, int whence);
    int (*cancelled)(void);
} nxmp3_io;
/* Ten-minute PCM limit keeps the legacy player's signed 32-bit byte offsets
 * bounded. Checkpoints own decoder history, including the bit reservoir. */
#define NXMP3_MAX_PCM (600*44100*4)
#define NXMP3_CHECKPOINTS 64
typedef struct {
    mp3dec_t decoder;
    int source,position;
} nxmp3_checkpoint;
typedef struct {
    mp3dec_t decoder;
    nxmp3_io io;
    int fd, used, eof, failed, pcm_used, pcm_at, position;
    int consumed, started, total, checkpoint_count,at_end;
    unsigned char input[16384];
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    nxmp3_checkpoint checkpoints[NXMP3_CHECKPOINTS];
} nxmp3_stream;

void nxmp3_reset(nxmp3_stream *s, const nxmp3_io *io, int fd);
/* Import only. Accept a complete supported frame and account for its Layer III
 * reservoir. Zero requests the existing decoder for an ambiguous stream. */
int nxmp3_probe_frame(const unsigned char *data, int available, int *reservoir, int *bytes);
int nxmp3_read(nxmp3_stream *s, void *data, unsigned int bytes);
/* Seek restores the nearest complete decoder checkpoint, then discards PCM.
 * EOF size comes from the checked catalog; no full-track decode on SEEK_END. */
int nxmp3_seek(nxmp3_stream *s, int offset, int whence);
#endif
