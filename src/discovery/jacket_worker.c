/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "nexus_block.h"
#include "nexus_exfat.h"
#include "nexus_jacket.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "nexus_mmce_internal.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

/* Signatures shared by the pinned guest libz and host zlib. */
extern unsigned long crc32(unsigned long,const unsigned char *,unsigned int);
extern int uncompress(unsigned char *,unsigned long *,const unsigned char *,unsigned long);

#define COVER_BYTES (320u*1024u)
#define COVER_SIDE 512u
#define CACHE_BYTES (48u*1024u*1024u)

static unsigned char png[COVER_BYTES],compressed[COVER_BYTES];
static unsigned char pixels[COVER_SIDE*(COVER_SIDE*4u+1u)];

static uint32_t big32(const unsigned char *p)
{
    return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];
}

/* Validate the image and strip unused ancillary data before handing it to
 * the legacy decoder. Luna Loader's ordinary non-interlaced PNGs fit here. */
static size_t checked_png(size_t length)
{
    unsigned side=0,stride=0,depth=0,color=0,palette=0,transparent=0;
    size_t at=8,out=8,payload=0;
    if(length<45||memcmp(png,"\211PNG\r\n\032\n",8))return 0;
    while(length-at>=12) {
        unsigned char *chunk=png+at,*type=chunk+4,*data=chunk+8;
        uint32_t size=big32(chunk);
        int keep=1,done=0;
        if(size>length-at-12||crc32(0,type,size+4)!=big32(data+size))return 0;
        if(at==8) {
            unsigned channels;
            if(memcmp(type,"IHDR",4)||size!=13)return 0;
            side=big32(data);depth=data[8];color=data[9];
            channels=color==0||color==3?1:color==2?3:color==4?2:color==6?4:0;
            if(!channels||!side||side>COVER_SIDE||big32(data+4)!=side||
               data[10]||data[11]||data[12])return 0;
            if(depth!=8&&((color!=0&&color!=3)||(depth!=1&&depth!=2&&depth!=4)))return 0;
            stride=(side*channels*depth+7)/8+1;
        } else if(!memcmp(type,"PLTE",4)) {
            if(payload||palette||transparent||color==0||color==4||!size||size%3||size>768)return 0;
            palette=size/3;
            if(color==3&&palette!=(1u<<depth))return 0;
        } else if(!memcmp(type,"tRNS",4)) {
            if(payload||transparent||!size||
               (!(color==0&&size==2)&&!(color==2&&size==6)&&!(color==3&&size<=palette)))return 0;
            transparent=1;
        } else if(!memcmp(type,"IDAT",4)) {
            if(color==3&&!palette)return 0;
            memcpy(compressed+payload,data,size);
            payload+=size;
        } else if(!memcmp(type,"IEND",4)) {
            unsigned row;
            unsigned long bytes=(unsigned long)side*stride;
            if(size||!payload||at+12!=length||uncompress(pixels,&bytes,compressed,payload)||
               bytes!=(unsigned long)side*stride)return 0;
            for(row=0;row<side;row++)if(pixels[row*stride]>4)return 0;
            done=1;
        } else {
            if(!(type[0]&32))return 0;
            keep=0;
        }
        if(keep) {
            memmove(png+out,chunk,size+12);
            out+=size+12;
        }
        if(done)return out;
        at+=size+12;
    }
    return 0;
}

static int cache_name(const char *name,char *key)
{
    char id[12];
    size_t n=strlen(name);
    if((n!=14&&n!=15)||strcasecmp(name+n-4,".png"))return 0;
    memcpy(id,name,n-4);
    id[n-4]=0;
    if(!nx_jacket_id(id,key))return 0;
    memcpy(key+11,".png",5);
    return 1;
}

struct source {int fd;uint64_t bytes;};

static int source_read(void *context,uint64_t offset,void *data,size_t size)
{
    struct source *s=context;
    size_t done=0;
    if(nx_block_range(s->bytes,offset,size))return -1;
    while(done<size) {
        ssize_t n=pread64(s->fd,(char *)data+done,size-done,(off64_t)(offset+done));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return -1;
        done+=(size_t)n;
    }
    return 0;
}

struct refresh {
    struct nx_exfat *volume;
    const char *root;
    char active,next;
    unsigned bytes;
};

static void jacket_path(char *out,const char *root,char bank,const char *name)
{
    sprintf(out,"%s/%c/%s",root,bank,name);
}

static int same_pixels(const char *path,size_t length)
{
    size_t at=0;
    unsigned char data[4096];
    struct stat info;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return 0;
    if(fstat(fd,&info)||!S_ISREG(info.st_mode)||(size_t)info.st_size!=length)goto end;
    while(at<length) {
        size_t count=length-at<sizeof(data)?length-at:sizeof(data);
        ssize_t n=read(fd,data,count);
        if(n<=0||memcmp(data,png+at,(size_t)n))break;
        at+=(size_t)n;
    }
end:
    close(fd);
    return at==length;
}

static int import_jacket(void *context,const char *relative,const struct nx_exfat_file *file)
{
    struct refresh *r=context;
    const char *name=relative+10; /* ART/PSBBN/ */
    char key[16],target[1024],prior[1024];
    size_t length,at=0;
    int fd;
    if(strlen(relative)<10||!cache_name(name,key)||file->length>COVER_BYTES||
       file->length!=file->valid_length)return NX_EX_OK;
    if(nx_exfat_read(r->volume,file,0,png,(size_t)file->length))return NX_EX_IO;
    length=checked_png((size_t)file->length);
    if(!length)return NX_EX_OK;
    if(length>CACHE_BYTES-r->bytes)return NX_EX_LIMIT;
    r->bytes+=(unsigned)length;
    jacket_path(target,r->root,r->next,key);
    jacket_path(prior,r->root,r->active,key);
    if(r->active&&same_pixels(prior,length))return link(prior,target)?NX_EX_IO:NX_EX_OK;
    fd=open(target,O_WRONLY|O_CREAT|O_EXCL,0644);
    if(fd<0)return NX_EX_IO;
    while(at<length) {
        ssize_t n=write(fd,png+at,length-at);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        at+=(size_t)n;
    }
    if(at!=length||fsync(fd))at=0;
    if(close(fd)||!at)return NX_EX_IO;
    return NX_EX_OK;
}

static int empty_bank(const char *root,char bank)
{
    char directory[1024],file[1024],key[16];
    DIR *dir;
    struct dirent *entry;
    int ok=1;
    sprintf(directory,"%s/%c",root,bank);
    dir=opendir(directory);
    if(!dir)return -1;
    do {
        errno=0;
        entry=readdir(dir);
        if(!entry) {if(errno)ok=0;break;}
        if(!strcmp(entry->d_name,".")||!strcmp(entry->d_name,".."))continue;
        if(!cache_name(entry->d_name,key)||strcmp(key,entry->d_name)) {ok=0;break;}
        jacket_path(file,root,bank,key);
        if(unlink(file)) {ok=0;break;}
    } while(entry);
    if(closedir(dir))ok=0;
    return ok?0:-1;
}

static int refresh(struct nx_exfat *volume,const char *root)
{
    char current[1024],pending[1024],target[2]={0,0},directory[1024];
    struct refresh r;
    ssize_t length;
    int result=1,bank=-1,lock=open(root,O_RDONLY|O_NOFOLLOW|O_DIRECTORY);
    if(lock<0)return 1;
    if(flock(lock,LOCK_EX|LOCK_NB))goto done;
    sprintf(current,"%s/current",root);
    sprintf(pending,"%s/.current",root);
    length=readlink(current,target,sizeof(target));
    if(length<0&&errno==ENOENT)target[0]=0;
    else if(length!=1||(target[0]!='a'&&target[0]!='b'))goto done;
    r.volume=volume;r.root=root;r.active=target[0];r.next=r.active=='a'?'b':'a';r.bytes=0;
    sprintf(directory,"%s/%c",root,r.next);
    bank=open(directory,O_RDONLY|O_NOFOLLOW|O_DIRECTORY);
    if(bank<0||empty_bank(root,r.next)||nx_exfat_walk_under(volume,"ART/PSBBN",import_jacket,&r)||fsync(bank))goto done;
    if(unlink(pending)&&errno!=ENOENT)goto done;
    target[0]=r.next;
    if(symlink(target,pending)||rename(pending,current)||fsync(lock))goto done;
    result=0;
done:
    if(bank>=0)close(bank);
    close(lock);
    return result;
}

int main(int argc,char **argv)
{
    struct source s;
    struct nx_reader reader;
    struct nx_hybrid_layout layout;
    struct nx_exfat volume;
    struct nx_linux_metadata meta;
    const char *disk=NX_MMCE_INTERNAL_PATH,*root=NX_JACKET_CACHE;
    int result=1;
#ifdef NX_JACKET_HOST
    if(argc!=3)return 2;
    disk=argv[1];root=argv[2];
#else
    (void)argv;
    if(argc!=1)return 2;
#endif
    if(strlen(root)>900)return 2;
    s.fd=open64(disk,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(s.fd<0)return 1;
    if(nx_linux_fstat64_metadata(s.fd,&meta))goto done;
#ifdef NX_JACKET_HOST
    if(!S_ISREG(meta.mode))goto done;
    s.bytes=meta.size;
#else
    if(!S_ISBLK(meta.mode)||meta.rdevice!=NX_MMCE_INTERNAL_RDEV||nx_linux_block_capacity(s.fd,&s.bytes))goto done;
#endif
    reader.size=s.bytes;reader.context=&s;reader.read_at=source_read;
    if(!nx_hybrid_layout(&reader,&layout)&&!nx_exfat_open(&volume,&reader,layout.exfat_offset,layout.exfat_length))
        result=refresh(&volume,root);
done:
    close(s.fd);
    return result;
}
