/* SPDX-License-Identifier: MIT */
/* Feed the decoder through the same seekable exFAT cursor as the target. */
#define _FILE_OFFSET_BITS 64
#include "movie_mp4.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

struct source {
    struct nx_exfat volume;
    struct nx_exfat_file file;
    struct nx_exfat_cursor cursor;
    const char *path;
};

struct result {
    FILE *video, *pcm;
    int frames, samples, stop_after, width, height;
    int64_t video_pts, audio_pts;
};

static int disk_read(void *context, uint64_t at, void *buf, size_t n)
{
    FILE *disk = context;
    return fseeko(disk, at, SEEK_SET) || fread(buf, 1, n, disk) != n;
}

static int select_file(void *context, const char *path, const struct nx_exfat_file *file)
{
    struct source *source = context;
    if (file->directory || strcmp(source->path, path)) return NX_EX_OK;
    if (!file->length || file->valid_length != file->length) return NX_EX_BAD;
    source->file = *file;
    return NX_EX_END;
}

static int movie_read(void *context, uint64_t at, void *buf, size_t n)
{
    struct source *source = context;
    return nx_exfat_cursor_read(&source->volume, &source->cursor, at, buf, n);
}

static int video(void *context, int64_t pts, int w, int h,
                 const uint8_t *const planes[3], const int stride[3])
{
    struct result *out = context;
    if (w != out->width || h != out->height || (out->frames && pts <= out->video_pts)) return -1;
    for (int p = 0; p < 3; ++p) {
        size_t width = p ? w/2 : w;
        int height = p ? h/2 : h;
        for (int y = 0; y < height; ++y)
            if (fwrite(planes[p]+y*stride[p], 1, width, out->video) != width) return -1;
    }
    out->video_pts = pts;
    out->frames++;
    return 0;
}

static int pcm(void *context, int64_t pts, int rate, int ch, const int16_t *data, int n)
{
    struct result *out = context;
    if (rate != 48000 || ch != 2 || (out->samples && pts <= out->audio_pts) ||
        fwrite(data, sizeof(*data)*ch, n, out->pcm) != (size_t)n) return -1;
    out->audio_pts = pts;
    out->samples += n;
    return 0;
}

static int stopped(void *context)
{
    struct result *out = context;
    return out->stop_after && out->frames >= out->stop_after;
}

int main(int argc, char **argv)
{
    if (argc != 5 && argc != 7 && argc != 9) return 2;
    int expected_frames = argc >= 7 ? atoi(argv[5]) : 240;
    int expected_samples = argc >= 7 ? atoi(argv[6]) : 384000;
    int width = argc == 9 ? atoi(argv[7]) : 320;
    int height = argc == 9 ? atoi(argv[8]) : 240;
    if (expected_frames <= 0 || expected_samples <= 0 || width <= 0 || height <= 0) return 2;
    struct source source = {.path=argv[2]};
    struct result result = {.width=width, .height=height};
    struct stat info;
    struct nx_hybrid_layout layout;
    FILE *file = fopen(argv[1], "rb");
    if (!file || fstat(fileno(file), &info) || !S_ISREG(info.st_mode)) return 1;
    struct nx_reader disk = {file, info.st_size, disk_read};
    if (nx_hybrid_layout(&disk, &layout) ||
        nx_exfat_open(&source.volume, &disk, layout.exfat_offset, layout.exfat_length) ||
        nx_exfat_walk_under(&source.volume, "Movies", select_file, &source) != NX_EX_END)
        return 1;
    struct nx_reader movie = {&source, source.file.length, movie_read};
    struct nx_movie_output output = {&result, video, pcm, stopped};
    /* Stop halfway into a GOP, then re-open the very same selection. */
    result.stop_after = 3;
    result.video = result.pcm = fopen("/dev/null", "wb");
    nx_exfat_cursor_init(&source.cursor, &source.file);
    if (!result.video || nx_movie_mp4_play(&movie, &output) != 1 || result.frames != 3)
        return 1;
    fclose(result.video);
    result = (struct result){.video=fopen(argv[3], "wb"), .pcm=fopen(argv[4], "wb"), .width=width, .height=height};
    nx_exfat_cursor_init(&source.cursor, &source.file);
    if (!result.video || !result.pcm) return 1;
    int err = nx_movie_mp4_play(&movie, &output);
    printf("decode=%d frames=%d stereo_samples=%d last_video_us=%lld last_audio_us=%lld\n",
           err, result.frames, result.samples, (long long)result.video_pts, (long long)result.audio_pts);
    return fclose(result.video) || fclose(result.pcm) || fclose(file) || err ||
           result.frames != expected_frames || result.samples < expected_samples ||
           result.samples - expected_samples >= 1024;
}
