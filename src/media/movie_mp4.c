/* SPDX-License-Identifier: MIT */
#include "movie_mp4.h"
#include <errno.h>
#include <stdio.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/mem.h>

struct input {
    const struct nx_reader *source;
    const struct nx_movie_output *output;
    int64_t position;
};

struct track {
    int index;
    AVCodecContext *decoder;
    AVRational clock;
};

static int stopped(void *opaque)
{
    struct input *in = opaque;
    return in->output->stopped(in->output->context);
}

static int input_read(void *opaque, uint8_t *dst, int count)
{
    struct input *in = opaque;
    int64_t left = (int64_t)in->source->size - in->position;
    if (stopped(in)) return AVERROR_EXIT;
    if (!left) return AVERROR_EOF;
    if (count > 32768) count = 32768; /* exFAT streaming reads are bounded. */
    if (count > left) count = (int)left;
    if (in->source->read_at(in->source->context, in->position, dst, count))
        return AVERROR(EIO);
    in->position += count;
    return count;
}

static int64_t input_seek(void *opaque, int64_t offset, int whence)
{
    struct input *in = opaque;
    int64_t end = (int64_t)in->source->size;
    int64_t base = 0;
    whence &= ~AVSEEK_FORCE;
    if (whence == AVSEEK_SIZE) return end;
    if (whence == SEEK_CUR) base = in->position;
    else if (whence == SEEK_END) base = end;
    else if (whence != SEEK_SET) return AVERROR(EINVAL);
    if (offset < -base || offset > end-base) return AVERROR(EINVAL);
    in->position = base + offset;
    return in->position;
}

static int open_track(AVFormatContext *format, struct track *track,
                      enum AVMediaType type, enum AVCodecID id, const char *name)
{
    int index = av_find_best_stream(format, type, -1, -1, NULL, 0);
    if (index < 0) return index;
    AVStream *stream = format->streams[index];
    if (stream->codecpar->codec_id != id) return AVERROR_DECODER_NOT_FOUND;
    const AVCodec *codec = avcodec_find_decoder_by_name(name);
    if (!codec) return AVERROR_DECODER_NOT_FOUND;
    track->decoder = avcodec_alloc_context3(codec);
    if (!track->decoder) return AVERROR(ENOMEM);
    int err = avcodec_parameters_to_context(track->decoder, stream->codecpar);
    if (err < 0) return err;
    track->decoder->pkt_timebase = stream->time_base;
    track->decoder->thread_count = 1;
    track->decoder->max_pixels = 720 * 576;
    track->clock = stream->time_base;
    track->index = index;
    return avcodec_open2(track->decoder, codec, NULL);
}

static int emit_audio(const struct nx_movie_output *out, AVFrame *frame, int64_t pts)
{
    int16_t pcm[1024 * 2];
    int channels = frame->ch_layout.nb_channels;
    if (frame->format != AV_SAMPLE_FMT_S32P || channels < 1 || channels > 2 ||
        frame->nb_samples > 1024 || frame->sample_rate <= 0)
        return AVERROR_INVALIDDATA;
    for (int ch = 0; ch < channels; ++ch) {
        const int32_t *plane = (const int32_t *)frame->extended_data[ch];
        for (int i = 0; i < frame->nb_samples; ++i)
            pcm[i*channels+ch] = (int16_t)(plane[i] >> 16);
    }
    return out->pcm(out->context, pts, frame->sample_rate, channels, pcm, frame->nb_samples);
}

static int decode(struct track *track, const AVPacket *packet, AVFrame *frame,
                  const struct nx_movie_output *out)
{
    int err = avcodec_send_packet(track->decoder, packet);
    if (err < 0) return err;
    while ((err = avcodec_receive_frame(track->decoder, frame)) >= 0) {
        int64_t ts = frame->best_effort_timestamp;
        if (out->stopped(out->context)) return AVERROR_EXIT;
        if (ts == AV_NOPTS_VALUE) return AVERROR_INVALIDDATA;
        int64_t pts = av_rescale_q(ts, track->clock, AV_TIME_BASE_Q);
        if (track->decoder->codec_type == AVMEDIA_TYPE_AUDIO)
            err = emit_audio(out, frame, pts);
        else if (frame->format == AV_PIX_FMT_YUV420P) {
            const uint8_t *planes[] = {frame->data[0], frame->data[1], frame->data[2]};
            err = out->video(out->context, pts, frame->width, frame->height, planes, frame->linesize);
        } else err = AVERROR_INVALIDDATA;
        av_frame_unref(frame);
        if (err) return err < 0 ? err : AVERROR_EXIT;
    }
    return err == AVERROR(EAGAIN) || err == AVERROR_EOF ? 0 : err;
}

int nx_movie_mp4_play(const struct nx_reader *source, const struct nx_movie_output *out)
{
    if (!source || !source->read_at || !source->size || source->size > INT64_MAX ||
        !out || !out->video || !out->pcm || !out->stopped) return AVERROR(EINVAL);
    struct input in = {source, out, 0};
    struct track video = {.index = -1}, audio = {.index = -1};
    AVFormatContext *format = avformat_alloc_context();
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    uint8_t *buf = av_malloc(32768);
    AVIOContext *io = buf ? avio_alloc_context(buf, 32768, 0, &in, input_read, NULL, input_seek) : NULL;
    int err = AVERROR(ENOMEM);
    if (!format || !frame || !packet || !io) goto done;
    format->pb = io;
    format->flags |= AVFMT_FLAG_CUSTOM_IO;
    format->interrupt_callback = (AVIOInterruptCB){stopped, &in};
    const AVInputFormat *mov = av_find_input_format("mov");
    if (!mov) { err = AVERROR_DEMUXER_NOT_FOUND; goto done; }
    err = avformat_open_input(&format, NULL, mov, NULL);
    if (err < 0) goto done;
    err = open_track(format, &video, AVMEDIA_TYPE_VIDEO, AV_CODEC_ID_MPEG4, "mpeg4");
    if (err < 0) goto done;
    err = open_track(format, &audio, AVMEDIA_TYPE_AUDIO, AV_CODEC_ID_AAC, "aac_fixed");
    if (err < 0 && err != AVERROR_STREAM_NOT_FOUND) goto done;
    while (!stopped(&in) && (err = av_read_frame(format, packet)) >= 0) {
        if (stopped(&in)) { err = AVERROR_EXIT; break; }
        if (packet->stream_index == video.index) err = decode(&video, packet, frame, out);
        else if (packet->stream_index == audio.index) err = decode(&audio, packet, frame, out);
        av_packet_unref(packet);
        if (err < 0) break;
    }
    if (stopped(&in)) err = AVERROR_EXIT;
    if (err == AVERROR_EOF) {
        err = decode(&video, NULL, frame, out);
        if (!err && audio.decoder) err = decode(&audio, NULL, frame, out);
    }
done:
    avcodec_free_context(&video.decoder);
    avcodec_free_context(&audio.decoder);
    avformat_close_input(&format);
    av_packet_free(&packet);
    av_frame_free(&frame);
    if (io) av_freep(&io->buffer);
    else av_free(buf);
    avio_context_free(&io);
    return err == AVERROR_EXIT ? 1 : err;
}
