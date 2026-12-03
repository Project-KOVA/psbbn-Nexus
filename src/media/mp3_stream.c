#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "mp3_stream.h"
#include <string.h>
#include <limits.h>

#ifndef NXMP3_FREESTANDING
int nxmp3_probe_frame(const unsigned char *data, int available, int *reservoir, int *bytes)
{
    L3_gr_info_t granules[4];
    bs_t bits;
    int frame, back, remaining, i, used = 0;
    if (available < 4 || !hdr_valid(data) || HDR_GET_LAYER(data) != 1 ||
        hdr_sample_rate_hz(data) != 44100 || !hdr_bitrate_kbps(data)) return 0;
    frame = hdr_frame_bytes(data, 0) + hdr_padding(data);
    if (frame < 40 || frame > available) return 0;
    bs_init(&bits, data + 4, frame - 4);
    if (HDR_IS_CRC(data)) get_bits(&bits, 16);
    back = L3_read_side_info(&bits, granules, data);
    if (back < 0 || back > *reservoir || bits.pos > bits.limit) return 0;
    for (i = 0; i < (HDR_IS_MONO(data) ? 2 : 4); ++i)
        used += granules[i].part_23_length;
    remaining = back + (bits.limit - bits.pos) / 8 - (used + 7) / 8;
    if (remaining < 0) return 0;
    *reservoir = MINIMP3_MIN(remaining, MAX_BITRESERVOIR_BYTES);
    *bytes = frame;
    return hdr_frame_samples(data);
}
#endif

void nxmp3_reset(nxmp3_stream *s, const nxmp3_io *io, int fd)
{
    memset(s, 0, sizeof(*s));
    s->io = *io;
    s->fd = fd;
    s->total = -1;
    mp3dec_init(&s->decoder);
}

static int next_frame(nxmp3_stream *s)
{
    mp3dec_frame_info_t info;
    int n, samples, i;
    s->pcm_at = s->pcm_used = 0;
    for (;;) {
        if (s->io.cancelled && s->io.cancelled()) return -1;
        while (!s->eof && s->used < (int)sizeof(s->input)) {
            n = s->io.read(s->fd, s->input+s->used,
                          sizeof(s->input)-(unsigned int)s->used);
            if (n < 0 || n > (int)sizeof(s->input)-s->used) {
                s->failed = 1; return -1;
            }
            if (!n) s->eof = 1;
            s->used += n;
        }
        if (!s->used) return 0;
        if (!s->started) {
            s->started=1;
            /* Explicitly skip ID3v2, including artwork containing sync-like
             * bytes. Never scan inside a tag or allocate its declared size. */
            if (s->used>=10 && !memcmp(s->input,"ID3",3)) {
                unsigned int tag;
                if ((s->input[6]|s->input[7]|s->input[8]|s->input[9])&128) {
                    s->failed=1; return -1;
                }
                tag=10u+((unsigned int)s->input[6]<<21)+((unsigned int)s->input[7]<<14)+
                    ((unsigned int)s->input[8]<<7)+s->input[9];
                if (s->input[3]==4 && (s->input[5]&16)) tag+=10;
                if (tag>16u*1024u*1024u || s->io.seek(s->fd,(int)tag,0)!=(int)tag) {
                    s->failed=1; return -1;
                }
                s->consumed=(int)tag; s->used=0; s->eof=0;
                continue;
            }
        }
        if (s->checkpoint_count<NXMP3_CHECKPOINTS &&
            (!s->checkpoint_count || s->position-s->checkpoints[s->checkpoint_count-1].position>=10*44100*4)) {
            nxmp3_checkpoint *c=&s->checkpoints[s->checkpoint_count++];
            c->decoder=s->decoder;c->source=s->consumed;c->position=s->position;
        }
        samples = mp3dec_decode_frame(&s->decoder, s->input, s->used,
                                     s->pcm, &info);
        n = info.frame_bytes;
        if (n < 0 || n > s->used) { s->failed = 1; return -1; }
        if (n) {
            s->consumed+=n;
            s->used -= n;
            for (i=0; i<s->used; ++i) s->input[i] = s->input[n+i];
        }
        if (samples) {
            if (info.hz != 44100 || (info.channels != 1 && info.channels != 2) || info.layer != 3 ||
                samples < 0 || samples > 1152) {
                s->failed = 1; return -1;
            }
            if (info.channels==1)
                for(i=samples-1;i>=0;--i)s->pcm[2*i]=s->pcm[2*i+1]=s->pcm[i];
            s->pcm_used = samples * 4;
            return 1;
        }
        if (!n) {
            /* No complete sync in a full buffer (or trailing bytes). Retain
             * three bytes across refills so a split header is never dropped. */
            if (s->eof) { s->used = 0; return 0; }
            for (i=0; i<3; ++i) s->input[i]=s->input[s->used-3+i];
            s->consumed+=s->used-3;
            s->used=3;
        }
    }
}

int nxmp3_read(nxmp3_stream *s, void *data, unsigned int bytes)
{
    unsigned char *out = (unsigned char *)data;
    unsigned int done=0, n;
    int result;
    if (s->failed || bytes > INT_MAX || (bytes && !data)) return -1;
    if(s->at_end)return 0;
    while (done < bytes) {
        if (s->pcm_at == s->pcm_used) {
            result=next_frame(s);
            if (result <= 0) return done ? (int)done : result;
        }
        n=(unsigned int)(s->pcm_used-s->pcm_at);
        if (n>bytes-done) n=bytes-done;
        if (s->position > NXMP3_MAX_PCM-(int)n) { s->failed=1; return -1; }
        memcpy(out+done, (unsigned char *)s->pcm+s->pcm_at, n);
        s->pcm_at+=(int)n; s->position+=(int)n; done+=n;
    }
    return (int)done;
}

int nxmp3_seek(nxmp3_stream *s, int offset, int whence)
{
    unsigned char discard[2352];
    int target, n;
    nxmp3_checkpoint *checkpoint=NULL;
    int i;
    if (s->failed || whence<0 || whence>2) return -1;
    if (whence==2) {
        if (s->total<0) {
            do { n=nxmp3_read(s,discard,sizeof(discard)); } while(n>0);
            if (n<0) return -1;
            s->total=s->position;
        }
        if ((offset>0 && s->total>NXMP3_MAX_PCM-offset) || offset < -s->total) return -1;
        offset+=s->total; whence=0;
    }
    if (whence==1) {
        int base=s->at_end?s->total:s->position;
        if ((offset>0 && base>INT_MAX-offset) ||
            (offset<0 && offset < -base)) return -1;
        target=base+offset;
    } else target=offset;
    if (target<0 || target>NXMP3_MAX_PCM || (s->total>=0 && target>s->total)) return -1;
    if(s->total>=0 && target==s->total){s->at_end=1;return target;}
    s->at_end=0;
    for(i=0;i<s->checkpoint_count;++i)
        if(s->checkpoints[i].position<=target &&
           (!checkpoint || s->checkpoints[i].position>checkpoint->position))checkpoint=&s->checkpoints[i];
    if (target<s->position || (checkpoint && checkpoint->position>s->position)) {
        int source=checkpoint?checkpoint->source:0;
        if (s->io.seek(s->fd,source,0)!=source) { s->failed=1; return -1; }
        if(checkpoint)s->decoder=checkpoint->decoder;else mp3dec_init(&s->decoder);
        s->position=checkpoint?checkpoint->position:0;
        s->consumed=source;s->started=source!=0;s->used=s->eof=s->pcm_at=s->pcm_used=0;
    }
    while (s->position<target) {
        n=target-s->position;
        if (n>(int)sizeof(discard)) n=sizeof(discard);
        n=nxmp3_read(s,discard,(unsigned int)n);
        if (n<=0) return -1;
    }
    return s->position;
}
