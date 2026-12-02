#ifndef NEXUS_MUSIC_MAP_H
#define NEXUS_MUSIC_MAP_H
#include <stdint.h>
#define NXMP3_MAP_PATH "/opt2/MusicCh/contents/NEXUS_MP3/library.nxm"
#define NXMP3_MANAGED_ROOT "/opt2/MusicCh/contents/NEXUS_MP3/"
#define NXMP3_CATALOG_DIR "/opt1/database/sqlite"
#define NXMP3_REFRESH_MAP NXMP3_CATALOG_DIR "/nexus-music.nxm"
#define NXMP3_REFRESH_PENDING NXMP3_CATALOG_DIR "/nexus-music.pending"
#define NXMP3_REFRESH_WORKER "/opt0/bn/nexus/music-refresh"
#define NXMP3_MAX_RECORDS 256
#define NXMP3_MAP_RECORD 816
#define NXMP3_MAX_FILE (64u*1024u*1024u)
typedef struct {
    uint32_t album,track,source,bytes,pcm_bytes,prefix_crc,serial;
    uint64_t modified;
    char path[768];
} nxmp3_record;
uint32_t nxmp3_crc(uint32_t crc,const unsigned char *data,unsigned int size);
int nxmp3_alias(const char *path,uint32_t *album,uint32_t *track);
int nxmp3_record_decode(const unsigned char *data,nxmp3_record *record);
#endif
