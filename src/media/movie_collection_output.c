/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE 1
#include "movie_mp4.h"
#include "movie_bundle.h"
#include "nexus_mmce_internal.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "music_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdarg.h>
#include <strings.h>
#include <dlfcn.h>
/* This libc's pthread prototypes use a later GCC keyword as a parameter name. */
#define __thread __nx_thread_parameter
#include <pthread.h>
#undef __thread
#include <sys/ioctl.h>
#include <sys/time.h>
#include <linux/soundcard.h>
#include <linux/ps2/dev.h>

extern int fwGsCheckRegDBuf(int *, int *), fwGsRegistDBuf(int, int, int);
extern int fwGsGetBufAddr(int), fwGsGetBufWidth(int), fwGsGetBufHeight(int);
extern int fwGsGetValueFRAME(void *);
extern void fwGsPutDispEnv(int);
extern void EndFrame__5BNAPIv(void), BeginFrame__5BNAPIv(void), FlushTextureGSCache__5BNAPIv(void);
extern int *ps2_gs_get_gparam(void); /* The first member is the open GS fd. */
extern void PadRead__5BNAPIv(void), bnDspExit__Fv(void), bnDspInit__Fv(void);
extern int GetPadState__5BNAPIv(void);
extern int g_dspFd;

/* The integrated dashboard swaps X and Circle for its Western controls. */
enum { COLLECTION_BACK = 0x4000 };

/* The target libc's posix_memalign tests the size for a power of two.
 * Its memalign implements arbitrary byte counts with the requested alignment. */
int __wrap_posix_memalign(void **result, size_t alignment, size_t bytes)
{
    if (alignment < sizeof(void *) || (alignment & (alignment-1))) return EINVAL;
    void *memory = memalign(alignment, bytes);
    if (!memory) return ENOMEM;
    *result = memory;
    return 0;
}

struct session {
    struct nx_movie_record saved;
    struct nx_exfat volume;
    struct nx_exfat_cursor cursor;
    int disk, audio, gs, width, height, cancelled, have_clock, rate, channels, audio_failed;
    int audio_flags, polling, finish_poll;
    int named_sample;
    pthread_t pad_thread;
    unsigned frames, pcm_frames;
    int64_t origin;
    uint32_t *pixels, *background;
    struct ps2_dispfb fb;
};

static int disk_read(void *ctx, uint64_t pos, void *buf, size_t size)
{
    struct session *s = ctx;
    if (size > 65536 || lseek64(s->disk, pos, SEEK_SET) != (off64_t)pos) return -1;
    while (size) {
        ssize_t n = read(s->disk, buf, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        size -= n;
        buf = (char *)buf+n;
    }
    return 0;
}

static int select_movie(void *ctx, const char *path, const struct nx_exfat_file *f)
{
    struct session *s = ctx;
    if (strcmp(path, s->saved.path)) return NX_EX_OK;
    if (f->directory || !f->length || f->valid_length != f->length) return NX_EX_BAD;
    if (s->named_sample) s->saved.bytes = f->length;
    else if (f->length != s->saved.bytes || f->modified_token != s->saved.modified) return NX_EX_BAD;
    nx_exfat_cursor_init(&s->cursor, f);
    return NX_EX_END;
}

static int movie_read(void *ctx, uint64_t pos, void *buf, size_t size)
{
    struct session *s = ctx;
    return nx_exfat_cursor_read(&s->volume, &s->cursor, pos, buf, size);
}

static int load_record(struct session *s, unsigned slot)
{
    char filename[80];
    int scanned = (slot & NX_MOVIE_SCAN_FLAG) != 0;
    if (scanned) snprintf(filename, sizeof(filename), NX_MOVIE_ENTRIES "/nxv-%08u.psm", slot & ~NX_MOVIE_SCAN_FLAG);
    else snprintf(filename, sizeof(filename), "/opt0/bn/nexus/movies/%08u.map", slot);
    FILE *map = fopen(filename, "rb");
    if (!map) return -1;
    /* Store fields consecutively, without the C struct's tail padding. */
    size_t length = NX_MOVIE_RECORD_BYTES;
    int valid = (!scanned || !fseek(map, -(long)length, SEEK_END)) &&
        fread(&s->saved, 1, length, map) == length && fgetc(map) == EOF &&
        !memcmp(s->saved.magic, "NXV1", 4) && memchr(s->saved.path, 0, sizeof(s->saved.path));
    fclose(map);
    return valid && s->saved.bytes ? 0 : -1;
}

static int open_movie(struct session *s, unsigned slot)
{
    s->named_sample = slot == NX_MOVIE_SAMPLE_SLOT;
    if (s->named_sample) strcpy(s->saved.path, NX_MOVIE_EXFAT_SAMPLE);
    else if (load_record(s, slot)) return -1;
    s->disk = open(NX_MMCE_INTERNAL_PATH, O_RDONLY);
    struct nx_linux_metadata meta;
    unsigned long long capacity;
    if (s->disk < 0 || nx_linux_fstat64_metadata(s->disk, &meta) ||
        (meta.mode & 0170000) != 0060000 || meta.rdevice != NX_MMCE_INTERNAL_RDEV ||
        nx_linux_block_capacity(s->disk, &capacity)) return -1;
    struct nx_reader disk = {s, capacity, disk_read};
    struct nx_hybrid_layout layout;
    if (nx_hybrid_layout(&disk, &layout) ||
        nx_exfat_open(&s->volume, &disk, layout.exfat_offset, layout.exfat_length) ||
        (!s->named_sample && s->saved.serial != s->volume.serial) ||
        nx_exfat_walk_under(&s->volume, "Movies", select_movie, s) != NX_EX_END) return -1;
    if (s->named_sample) return 0;
    uint8_t prefix[4096];
    size_t n = s->saved.bytes < sizeof(prefix) ? (size_t)s->saved.bytes : sizeof(prefix);
    return movie_read(s, 0, prefix, n) || (nxmp3_crc(~0u, prefix, n)^~0u) != s->saved.crc ? -1 : 0;
}

int nx_movie_collection_duration(unsigned slot)
{
    if (slot != NX_MOVIE_SAMPLE_SLOT && (slot & NX_MOVIE_SCAN_FLAG)) {
        char path[80], magic[4];
        int seconds;
        snprintf(path,sizeof(path), NX_MOVIE_ENTRIES "/nxv-%08u.psm", slot & ~NX_MOVIE_SCAN_FLAG);
        FILE *entry=fopen(path,"rb");
        if (entry) {
            int cached=!fseek(entry,66768,SEEK_SET) && fread(magic,1,4,entry)==4 &&
                !memcmp(magic,"NXI1",4) && fread(&seconds,1,4,entry)==4;
            fclose(entry);
            if (cached) return seconds;
        }
    }
    /* Earlier catalogs have only the playback record. Resolve the selected
       source through the same checks as Play, then read its movie header. */
    struct session s={0};
    s.disk=-1;
    int seconds=-1;
    if (!open_movie(&s,slot)) {
        struct nx_reader source={&s,s.saved.bytes,movie_read};
        seconds=nx_movie_duration(&source);
    }
    if (s.disk>=0) close(s.disk);
    return seconds;
}

int nx_movie_collection_size(unsigned slot, uint64_t *bytes)
{
    struct session s={0};
    s.disk=-1;
    int result=slot==NX_MOVIE_SAMPLE_SLOT ? open_movie(&s,slot) : load_record(&s,slot);
    if (s.disk>=0) close(s.disk);
    if (!result) *bytes=s.saved.bytes;
    return result;
}

typedef int (*stock_movie_play)(void *, int *);
typedef int32_t (*stock_file_seek)(int, int32_t, int);
static struct {
    struct session *session;
    stock_file_seek seek;
    char alias[80];
    int fd;
    uint64_t position;
    uint64_t bytes_read;
} psm_stream;

static int psm_open(const char *path, int flags, ...)
{
    const char *name = !strncmp(path,"file:",5) ? path+5 : path;
    if (psm_stream.session && !strcmp(name,psm_stream.alias)) {
        if (flags != O_RDONLY || psm_stream.fd >= 0) { errno=EACCES; return -1; }
        psm_stream.position=0;
        return psm_stream.fd=dup(psm_stream.session->disk);
    }
    if (flags&O_CREAT) {
        va_list args;
        va_start(args,flags);
        int mode=va_arg(args,int);
        va_end(args);
        return open(path,flags,mode);
    }
    return open(path,flags);
}

static int is_psm_fd(int fd)
{
    return psm_stream.session && fd >= 0 && fd == psm_stream.fd;
}

static ssize_t psm_read(int fd, void *data, size_t size)
{
    if (!is_psm_fd(fd)) return read(fd,data,size);
    if (psm_stream.position>=psm_stream.session->saved.bytes) return 0;
    uint64_t available=psm_stream.session->saved.bytes-psm_stream.position;
    if (size>available) size=(size_t)available;
    size_t done=0;
    while (done<size) {
        size_t chunk=size-done;
        if (chunk>65536) chunk=65536;
        if (movie_read(psm_stream.session,psm_stream.position,(char *)data+done,chunk)) {
            errno=EIO;
            return done ? (ssize_t)done : -1;
        }
        psm_stream.position+=chunk;
        psm_stream.bytes_read+=chunk;
        done+=chunk;
    }
    return done;
}

/* Sony imports the original o32 lseek. The wrapper's off_t uses the
 * large-file ABI, which passes the offset and origin in different registers. */
static int32_t psm_seek(int fd, int32_t offset, int origin)
{
    if (!is_psm_fd(fd)) return psm_stream.seek(fd,offset,origin);
    uint64_t size=psm_stream.session->saved.bytes;
    int64_t pos=offset;
    if (origin==SEEK_CUR) pos+=(int64_t)psm_stream.position;
    else if (origin==SEEK_END) pos+=(int64_t)size;
    /* The stock reader probes the stream with ordinary 32-bit file seeks.
       A seek past EOF is valid, and a subsequent read must return EOF. */
    if (pos<0 || pos>INT32_MAX ||
        (origin!=SEEK_SET && origin!=SEEK_CUR && origin!=SEEK_END)) {
        fprintf(stderr,"Nexus PSM: invalid seek offset %ld origin %d from %llu\n",
                (long)offset,origin,(unsigned long long)psm_stream.position);
        errno=pos>INT32_MAX ? EOVERFLOW : EINVAL;
        return -1;
    }
    psm_stream.position=(uint64_t)pos;
    return (int32_t)pos;
}

static int psm_close(int fd)
{
    if (is_psm_fd(fd)) psm_stream.fd=-1;
    return close(fd);
}

int nx_movie_psm_supported(const struct nx_reader *);
int nx_movie_collection_run(unsigned slot);

int nx_movie_collection_play(unsigned slot, void *stock, stock_movie_play play, void *amx, int *args)
{
    struct session s={.disk=-1};
    if (slot==NX_MOVIE_SAMPLE_SLOT || !(slot&NX_MOVIE_SCAN_FLAG) || load_record(&s,slot))
        return nx_movie_collection_run(slot);
    const char *ext=strrchr(s.saved.path,'.');
    if (!ext || strcasecmp(ext,".psm")) return nx_movie_collection_run(slot);
    int result=-1;
    if (psm_stream.session || open_movie(&s,slot)) goto done;
    struct nx_reader source={&s,s.saved.bytes,movie_read};
    if (!nx_movie_psm_supported(&source)) goto done;
    /* File I/O slots in the pinned Sony movie.so. Scope the redirection to
       this call and this exact catalog alias. The stock PSS/IPU code is untouched. */
    enum { STOCK_SEEK_SLOT = 2 };
    static const struct { size_t offset; const char *symbol; void *hook; } ops[]={
        {0x597cc,"open",psm_open},{0x59360,"read",psm_read},
        [STOCK_SEEK_SLOT]={0x590d4,"lseek",psm_seek},{0x59878,"close",psm_close}
    };
    unsigned char *reader=dlsym(stock,"strFileOpenAndGetFileSize");
    const uint32_t *entry=(const uint32_t *)reader;
    void *prior[sizeof(ops)/sizeof(ops[0])];
    if (!entry || entry[0]!=0x3c1c0006u || entry[1]!=0x279c0b50u || entry[2]!=0x0399e021u) {
        fprintf(stderr,"Nexus PSM: stock file reader does not match the pinned module\n");
        goto done;
    }
    /* The stock module imports these functions through the dashboard's global
       scope. It has no dependency list for a handle-local libc lookup. */
    for (unsigned i=0; i<sizeof(ops)/sizeof(ops[0]); ++i) {
        prior[i]=dlsym(RTLD_DEFAULT,ops[i].symbol);
        if (!prior[i] || *(void **)(reader+ops[i].offset)!=prior[i]) {
            fprintf(stderr,"Nexus PSM: stock file reader import %s did not resolve\n",ops[i].symbol);
            goto done;
        }
    }
    snprintf(psm_stream.alias,sizeof(psm_stream.alias),NX_MOVIE_ENTRIES "/nxv-%08u.psm",slot&~NX_MOVIE_SCAN_FLAG);
    psm_stream.session=&s;
    psm_stream.seek=(stock_file_seek)prior[STOCK_SEEK_SLOT];
    psm_stream.fd=-1;
    psm_stream.bytes_read=0;
    for (unsigned i=0; i<sizeof(ops)/sizeof(ops[0]); ++i) *(void **)(reader+ops[i].offset)=ops[i].hook;
    result=play(amx,args);
    for (unsigned i=0; i<sizeof(ops)/sizeof(ops[0]); ++i) *(void **)(reader+ops[i].offset)=prior[i];
    if (psm_stream.fd>=0) close(psm_stream.fd);
    psm_stream.session=NULL;
    fprintf(stderr,"Nexus PSM: stock player result %d, exFAT bytes read %llu\n",
            result,(unsigned long long)psm_stream.bytes_read);
done:
    if (s.disk>=0) close(s.disk);
    return result;
}

static void read_back(struct session *s)
{
    PadRead__5BNAPIv();
    if (GetPadState__5BNAPIv() & COLLECTION_BACK)
        __atomic_store_n(&s->cancelled,1,__ATOMIC_RELEASE);
}

static void *watch_back(void *ctx)
{
    struct session *s = ctx;
    while (!__atomic_load_n(&s->finish_poll,__ATOMIC_ACQUIRE)) {
        read_back(s);
        usleep(10000);
    }
    return NULL;
}

static int stopped(void *ctx)
{
    struct session *s=ctx;
    if (!s->polling) read_back(s);
    return __atomic_load_n(&s->cancelled,__ATOMIC_ACQUIRE);
}

static int64_t now_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec*1000000 + tv.tv_usec;
}

static int due(struct session *s, int64_t pts)
{
    if (!s->have_clock) { s->origin = now_us()-pts; s->have_clock = 1; }
    while (!stopped(s)) {
        int64_t delay = pts - (now_us()-s->origin);
        if (delay <= 0) return 0;
        usleep(delay < 10000 ? (unsigned)delay : 10000);
    }
    return 1;
}

static unsigned clip(int value)
{
    return value <= 0 ? 0u : value >= 255 ? 255u : (unsigned)value;
}

static int picture(void *ctx, int64_t pts, int w, int h, const uint8_t *const planes[3], const int stride[3])
{
    struct session *s = ctx;
    if (due(s, pts)) return 1;
    /* Decode to 4:3 NTSC canvas. Keep square-pixel source proportions when
     * the dashboard uses separate 224-line fields. */
    int draw_w = s->width, draw_h = s->height;
    if ((int64_t)w*3 > (int64_t)h*4) draw_h = (int)((int64_t)draw_h*h*4/(3*w));
    else draw_w = (int)((int64_t)draw_w*w*3/(4*h));
    if (!draw_w || !draw_h) return -1;
    int x0=(s->width-draw_w)/2, y0=(s->height-draw_h)/2;
    for (int y = 0; y < draw_h; y++) {
        int sy = y*h/draw_h;
        const uint8_t *yp = planes[0]+sy*stride[0], *up = planes[1]+(sy/2)*stride[1];
        const uint8_t *vp = planes[2]+(sy/2)*stride[2];
        uint32_t *row = s->pixels+(y+y0)*s->width+x0;
        unsigned sx = 0, step = ((unsigned)w << 16)/draw_w;
        for (int x = 0; x < draw_w; ++x, sx+=step) {
            unsigned at = sx >> 16;
            int l = 298*(yp[at]-16)+128, u = up[at/2]-128, v = vp[at/2]-128;
            row[x] = clip((l+409*v)>>8) | (clip((l-100*u-208*v)>>8)<<8) | (clip((l+516*u)>>8)<<16);
        }
    }
    struct ps2_image img = {.ptr=s->pixels, .fbp=s->fb.fbp*32, .fbw=s->fb.fbw,
        .psm=s->fb.psm, .x=s->fb.dbx, .y=s->fb.dby, .w=s->width, .h=s->height};
    if (ioctl(s->gs, PS2IOC_LOADIMAGE, &img) < 0) return -1;
    ++s->frames;
    return 0;
}

static int setup_pcm(struct session *s, int rate, int channels)
{
    /* bnDspExit ends the sound command session. The dashboard retains its
     * exclusive descriptor for ordinary PCM and for restoring its sounds. */
    int fd = g_dspFd;
    if (fd < 0) return -1;
    int fmt = AFMT_S16_LE, actual_rate = rate, stereo = channels-1;
    s->audio_flags = fcntl(fd,F_GETFL);
    if (s->audio_flags < 0 || fcntl(fd,F_SETFL,s->audio_flags|O_NONBLOCK)<0) return -1;
    if (ioctl(fd,SNDCTL_DSP_SETFMT,&fmt) < 0 || fmt != AFMT_S16_LE ||
        ioctl(fd,SNDCTL_DSP_STEREO,&stereo) < 0 ||
        ioctl(fd,SNDCTL_DSP_SPEED,&actual_rate) < 0 || actual_rate != rate) {
        fprintf(stderr,"Nexus movie PCM format: errno %d, format %d, rate %d\n",
                errno,fmt,actual_rate);
        fcntl(fd,F_SETFL,s->audio_flags);
        return -1;
    }
    return fd;
}

static int pcm(void *ctx, int64_t pts, int rate, int channels, const int16_t *data, int samples)
{
    struct session *s = ctx;
    if (s->audio_failed || !samples) return stopped(s);
    if (s->audio < 0) {
        s->audio = setup_pcm(s,rate,channels);
        if (s->audio < 0) { s->audio_failed=1; return stopped(s); }
        s->rate=rate; s->channels=channels;
    }
    if (s->rate!=rate || s->channels!=channels) return -1;
    if (due(s, pts-20000)) return 1;
    const char *at = (const char *)data;
    int size = samples*channels*sizeof(*data);
    while (size && !stopped(s)) {
        int n = write(s->audio, at, size);
        if (n < 0 && (errno==EAGAIN || errno==EINTR)) { usleep(2000); continue; }
        if (n <= 0) {
            fprintf(stderr,"Nexus movie PCM write: result %d, errno %d\n",n,errno);
            s->audio_failed=1;
            return stopped(s);
        }
        size-=n; at+=n;
    }
    if (!stopped(s)) s->pcm_frames += samples;
    return stopped(s);
}

int nx_movie_collection_run(unsigned slot)
{
    struct session s = {.disk=-1, .audio=-1};
    int err=-1;
    const char *phase="movie source open";
    if (open_movie(&s, slot)) goto done;
    phase="GS setup";
    int *gp = ps2_gs_get_gparam();
    if (!gp || (s.gs=*gp)<0) goto done;
    int display, draw;
    int flip = fwGsCheckRegDBuf(&display, &draw);
    if (flip < 0) goto done;
    s.width = fwGsGetBufWidth(display);
    s.height = fwGsGetBufHeight(display);
    uint64_t frame = 0;
    fwGsGetValueFRAME(&frame);
    s.fb.psm = (frame >> 24) & 63;
    s.fb.fbp = fwGsGetBufAddr(display);
    s.fb.fbw = (s.width+63)/64;
    if (s.fb.psm!=0 || s.fb.fbp<0 || s.width<=0 || s.width>720 ||
        s.height<=0 || s.height>576) goto done;
    size_t screen_bytes = s.width*s.height*sizeof(*s.pixels);
    s.pixels = memalign(64,screen_bytes);
    s.background = memalign(64,screen_bytes);
    if (!s.pixels || !s.background) goto done;
    memset(s.pixels,0,screen_bytes);
    /* Match the stock player's EndFrame/BeginFrame pair. EndFrame consumes
     * the outstanding GS FINISH event. BeginFrame submits the next draw
     * chain so the collection renderer can wait for FINISH again. */
    EndFrame__5BNAPIv();
    /* Movie playback owns this visible buffer until the signed player returns. */
    fwGsRegistDBuf(-1,-1,1);
    struct ps2_image screen = {.ptr=s.background, .fbp=s.fb.fbp*32, .fbw=s.fb.fbw,
        .psm=s.fb.psm, .w=s.width, .h=s.height};
    if (ioctl(s.gs,PS2IOC_STOREIMAGE,&screen)<0) {
        fwGsRegistDBuf(display,draw,flip);
        BeginFrame__5BNAPIv();
        goto done;
    }
    fwGsPutDispEnv(display);
    bnDspExit__Fv();
    s.polling = pthread_create(&s.pad_thread,NULL,watch_back,&s)==0;
    struct nx_reader reader={&s,s.saved.bytes,movie_read};
    struct nx_movie_output out={&s,picture,pcm,stopped};
    phase="MP4 decode/output";
    err = nx_movie_mp4_play(&reader,&out);
    if (s.polling) {
        __atomic_store_n(&s.finish_poll,1,__ATOMIC_RELEASE);
        pthread_join(s.pad_thread,NULL);
    }
    if (s.audio>=0) {
        if (err) ioctl(s.audio,SNDCTL_DSP_RESET,0);
        else ioctl(s.audio,SNDCTL_DSP_SYNC,0);
        fcntl(s.audio,F_SETFL,s.audio_flags);
    }
    if (ioctl(s.gs,PS2IOC_LOADIMAGE,&screen)<0) err=-1;
    fwGsPutDispEnv(draw);
    bnDspInit__Fv();
    fwGsRegistDBuf(display,draw,flip);
    BeginFrame__5BNAPIv();
    FlushTextureGSCache__5BNAPIv();
    /* Consume Back release before the stock screen handles input again. */
    while (s.cancelled && (GetPadState__5BNAPIv() & COLLECTION_BACK)) { usleep(8000); PadRead__5BNAPIv(); }
done:
    fprintf(stderr,"Nexus Movie slot %u: %s, result %d, pictures %u, PCM frames %u, back %d\n",
            slot,phase,err,s.frames,s.pcm_frames,s.cancelled);
    free(s.pixels);
    free(s.background);
    if (s.disk>=0) close(s.disk);
    return err < 0 ? -1 : 0;
}
