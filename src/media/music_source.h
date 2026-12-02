#ifndef NEXUS_MUSIC_SOURCE_H
#define NEXUS_MUSIC_SOURCE_H
#include "music_map.h"
int nxmp3_source_open(const nxmp3_record *record);
int nxmp3_source_read(int fd,void *data,unsigned int size);
int nxmp3_source_seek(int fd,int offset,int whence);
int nxmp3_source_close(int fd);
#endif
