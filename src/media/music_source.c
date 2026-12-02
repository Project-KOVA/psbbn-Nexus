/* A private read-only internal-HDD reader; never mounts or writes exFAT. */
#include "nexus_mmce_internal.h"
#include "music_source.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include <string.h>
extern int nxmp3_original_open(const char *,int,int);
extern int nxmp3_original_read(int,void *,unsigned int);
extern int nxmp3_original_seek(int,int,int);
extern int nxmp3_original_close(int);
extern int nxmp3_original_ioctl(int,unsigned int,void *);
extern int nxmp3_raw_fstat64(int,void *);
extern int nxmp3_raw_seek64(int,unsigned int,unsigned int,void *);
static struct nx_exfat volume;
static struct nx_exfat_cursor cursor;
static struct nx_hybrid_layout layout;
static struct nx_reader disk;
static int source_fd=-1,exfat,position;
static uint64_t disk_bytes;
static const nxmp3_record *opening;
static unsigned int found;
static int read_at(void *unused,uint64_t at,void *buffer,size_t size)
{
    uint64_t actual;unsigned int done=0;int n;(void)unused;
    if(at>disk_bytes || size>disk_bytes-at || size>65536)return -1;
    if(nxmp3_raw_seek64(source_fd,(unsigned int)(at>>32),(unsigned int)at,&actual)||actual!=at)return -1;
    while(done<size){n=nxmp3_original_read(source_fd,(unsigned char *)buffer+done,(unsigned int)size-done);if(n<=0)return -1;done+=(unsigned int)n;}
    return 0;
}
static int select_file(void *unused,const char *path,const struct nx_exfat_file *f)
{
    (void)unused;
    if(strcmp(path,opening->path))return NX_EX_OK;
    if(f->length!=opening->bytes || f->valid_length!=f->length || f->modified_token!=opening->modified)return NX_EX_BAD;
    nx_exfat_cursor_init(&cursor,f);found=1;return NX_EX_END;
}
int nxmp3_source_open(const nxmp3_record *record)
{
    unsigned char prefix[4096];unsigned int n,sectors;
    union {unsigned int words[26];uint64_t align;} meta;
    int result,end;
    if(source_fd>=0)return -1;
    exfat=(int)record->source;position=0;
    source_fd=nxmp3_original_open(exfat?NX_MMCE_INTERNAL_PATH:record->path,0,0);
    if(source_fd<0)return -1;
    if(exfat){
        if(nxmp3_raw_fstat64(source_fd,meta.words)||(meta.words[6]&0170000)!=0060000||meta.words[10]!=NX_MMCE_INTERNAL_RDEV||
           nxmp3_original_ioctl(source_fd,0x40041272u,&disk_bytes)||
           nxmp3_original_ioctl(source_fd,0x20001260u,&sectors)||disk_bytes!=(uint64_t)sectors*512)goto failed;
        disk.context=0;disk.size=disk_bytes;disk.read_at=read_at;
        if(nx_hybrid_layout(&disk,&layout)||nx_exfat_open(&volume,&disk,layout.exfat_offset,layout.exfat_length)||volume.serial!=record->serial)goto failed;
        opening=record;found=0;
        result=nx_exfat_walk_under(&volume,"Music",select_file,0);
        opening=0;
        if(result!=NX_EX_END||!found)goto failed;
    }else{
        if(nxmp3_raw_fstat64(source_fd,meta.words)||(meta.words[6]&0170000)!=0100000)goto failed;
        end=nxmp3_original_seek(source_fd,0,2);
        if(end<0||(unsigned int)end!=record->bytes||nxmp3_original_seek(source_fd,0,0))goto failed;
    }
    n=record->bytes<sizeof(prefix)?record->bytes:sizeof(prefix);
    if(nxmp3_source_read(source_fd,prefix,n)!=(int)n||
       (nxmp3_crc(~0u,prefix,n)^~0u)!=record->prefix_crc||nxmp3_source_seek(source_fd,0,0))goto failed;
    return source_fd;
failed:
    nxmp3_original_close(source_fd);source_fd=-1;return -1;
}
int nxmp3_source_read(int fd,void *data,unsigned int size)
{
    int n;
    if(fd!=source_fd||size>65536)return -1;
    if(!exfat){
        unsigned int done=0;
        while(done<size){n=nxmp3_original_read(fd,(unsigned char *)data+done,size-done);if(n<0)return -1;if(!n)break;done+=(unsigned int)n;}
        return (int)done;
    }
    if((uint64_t)position>cursor.file.length)return -1;
    if(size>cursor.file.length-(unsigned int)position)size=(unsigned int)(cursor.file.length-(unsigned int)position);
    n=nx_exfat_cursor_read(&volume,&cursor,(unsigned int)position,data,size);
    if(n)return -1;
    position+=(int)size;return (int)size;
}
int nxmp3_source_seek(int fd,int at,int whence)
{
    int base;
    if(fd!=source_fd)return -1;
    if(!exfat)return nxmp3_original_seek(fd,at,whence);
    if(whence<0||whence>2)return -1;
    base=whence==0?0:whence==1?position:(int)cursor.file.length;
    if(at < -base || at>(int)cursor.file.length-base)return -1;
    position=base+at;return position;
}
int nxmp3_source_close(int fd)
{
    if(fd!=source_fd)return -1;
    source_fd=-1;return nxmp3_original_close(fd);
}
