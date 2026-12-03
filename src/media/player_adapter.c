/* Scoped first-preview adapter for the original player's HDD file calls.
 * All other paths and descriptors retain their original libc operations. */
#include "mp3_stream.h"
#include "music_map.h"
#include "music_source.h"
#include <pthread.h>
#include <string.h>

extern int nxmp3_original_open(const char *, int, int);
extern int nxmp3_original_read(int, void *, unsigned int);
extern int nxmp3_original_seek(int, int, int);
extern int nxmp3_original_close(int);
extern int nxmp3_original_lock(pthread_mutex_t *);
extern int nxmp3_original_unlock(pthread_mutex_t *);

unsigned int nxmp3_original_gp;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static nxmp3_stream stream;
static int active_fd = -1;
static int managed;
static volatile int cancelled;
/* Observable counters are private to this payload, never stock state. */
unsigned int nxmp3_opens, nxmp3_closes, nxmp3_reads, nxmp3_errors;
static int is_cancelled(void){return cancelled!=0;}
static unsigned int u32(const unsigned char *p)
{return p[0]|(unsigned int)p[1]<<8|(unsigned int)p[2]<<16|(unsigned int)p[3]<<24;}
static int read_full(int fd,unsigned char *p,unsigned int size)
{
    unsigned int done=0;int n;
    while(done<size){n=nxmp3_original_read(fd,p+done,size-done);if(n<=0)return -1;done+=(unsigned int)n;}
    return 0;
}
static int load_record(int alias,unsigned int album,unsigned int track,nxmp3_record *selected)
{
    unsigned char header[24],row[NXMP3_MAP_RECORD],extra;
    unsigned int count,i,crc=~0u,matches=0;nxmp3_record record;int fd,result=-1;
    if(alias==2){
        fd=nxmp3_original_open(NXMP3_REFRESH_PENDING,0,0);
        if(fd>=0){nxmp3_original_close(fd);return -1;}
    }
    fd=nxmp3_original_open(alias==2?NXMP3_REFRESH_MAP:NXMP3_MAP_PATH,0,0);if(fd<0)return -1;
    if(read_full(fd,header,sizeof(header))||memcmp(header,"NXMP3M02",8)||u32(header+12)!=NXMP3_MAP_RECORD||u32(header+20))goto done;
    count=u32(header+8);if(!count||count>NXMP3_MAX_RECORDS)goto done;
    for(i=0;i<count;++i){
        if(read_full(fd,row,sizeof(row))||nxmp3_record_decode(row,&record))goto done;
        crc=nxmp3_crc(crc,row,sizeof(row));
        if(record.album==album&&record.track==track){*selected=record;++matches;}
    }
    if(matches==1&&(crc^~0u)==u32(header+16)&&nxmp3_original_read(fd,&extra,1)==0)result=0;
done:nxmp3_original_close(fd);return result;
}

int nxmp3_player_open(const char *path, int flags, int mode)
{
    nxmp3_io io;
    int fd, end,alias;unsigned int album=0,track=0;nxmp3_record record;
    static const char selected[]="/opt2/MusicCh/contents/NEXUS_MP3/track01.mp3";
    static const char album_view[]="/opt2/MusicCh/contents/NEXUS_MP3/track01.pcm";
    /* Album playback constructs a PCM-view name; Favorites supplies the saved
     * URI. Both refer to the same real .mp3 file, never renamed MP3 bytes. */
    alias=nxmp3_alias(path,&album,&track);
    if(alias<0)return -1;
    if (!alias && (!path || (strcmp(path,selected) && strcmp(path,album_view))))
        return nxmp3_original_open(path,flags,mode);
    if (flags) return -1;
    nxmp3_original_lock(&mutex);
    if (active_fd>=0) { nxmp3_original_unlock(&mutex); return -1; }
    managed=alias!=0;
    if(managed){
        if(load_record(alias,album,track,&record)){nxmp3_original_unlock(&mutex);return -1;}
        fd=nxmp3_source_open(&record);
    }else fd=nxmp3_original_open(selected,flags,mode);
    if (fd<0) { nxmp3_original_unlock(&mutex); return fd; }
    end=managed?(int)record.bytes:nxmp3_original_seek(fd,0,2);
    if (end<=0 || (unsigned int)end>NXMP3_MAX_FILE ||
        (!managed&&nxmp3_original_seek(fd,0,0)!=0)) {
        nxmp3_original_close(fd); ++nxmp3_errors;
        nxmp3_original_unlock(&mutex); return -1;
    }
    io.read=managed?nxmp3_source_read:nxmp3_original_read;
    io.seek=managed?nxmp3_source_seek:nxmp3_original_seek;
    io.cancelled=is_cancelled;cancelled=0;
    nxmp3_reset(&stream,&io,fd);
    if(managed)stream.total=(int)record.pcm_bytes;
    active_fd=fd; ++nxmp3_opens;
    nxmp3_original_unlock(&mutex);
    return fd;
}

int nxmp3_player_read(int fd, void *data, unsigned int size)
{
    int n;
    nxmp3_original_lock(&mutex);
    if (active_fd<0 || fd!=active_fd) {
        nxmp3_original_unlock(&mutex);
        return nxmp3_original_read(fd,data,size);
    }
    /* The stock HDD reader requests 282,240 PCM bytes per batch.
     * The decoder fills the caller's buffer one frame at a time. */
    if (size > NXMP3_MAX_PCM) n = -1;
    else n = nxmp3_read(&stream, data, size);
    if (n<0) ++nxmp3_errors;
    ++nxmp3_reads;
    nxmp3_original_unlock(&mutex);
    return n;
}

int nxmp3_player_seek(int fd, int offset, int whence)
{
    int n;
    nxmp3_original_lock(&mutex);
    if (active_fd<0 || fd!=active_fd) {
        nxmp3_original_unlock(&mutex);
        return nxmp3_original_seek(fd,offset,whence);
    }
    if (offset>NXMP3_MAX_PCM || offset<-NXMP3_MAX_PCM) n=-1;
    else n=nxmp3_seek(&stream,offset,whence);
    if (n<0) ++nxmp3_errors;
    nxmp3_original_unlock(&mutex);
    return n;
}

int nxmp3_player_close(int fd)
{
    int n;
    if(active_fd>=0&&fd==active_fd)cancelled=1;
    nxmp3_original_lock(&mutex);
    if (fd==active_fd && active_fd>=0) {
        active_fd=-1; memset(&stream,0,sizeof(stream)); ++nxmp3_closes;
        n=managed?nxmp3_source_close(fd):nxmp3_original_close(fd);
        managed=0;nxmp3_original_unlock(&mutex);return n;
    }
    /* Serialize close and fd retirement with reads/seeks to prevent reuse. */
    n=nxmp3_original_close(fd);
    nxmp3_original_unlock(&mutex);
    return n;
}

/* The boot gateway first relocates the private GOT. No stock GOT entry is
 * replaced: original lazy binding therefore remains owned by the loader. */
void nxmp3_bind(unsigned int delta)
{
    unsigned int *slots=(unsigned int *)(0x601461d4u+delta);
    nxmp3_original_gp=0x6014c8a0u+delta;
    slots[0]=(unsigned int)nxmp3_player_open;
    slots[1]=(unsigned int)nxmp3_player_read;
    slots[2]=(unsigned int)nxmp3_player_seek;
    slots[3]=(unsigned int)nxmp3_player_close;
}
