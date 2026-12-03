/* SPDX-License-Identifier: MIT */
#include "nexus_mmce_browse.h"
#include "nexus_exfat.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#ifdef NX_MMCE_FIXTURE
extern int nx_mmce_fixture(struct nx_mmce_browse *);
#endif
static int transact(int fd, struct nx_mmce_browse *q)
{
#ifndef NX_MMCE_FIXTURE
    int n, result;
#endif
    q->abi=NX_MMCE_ABI;
#ifdef NX_MMCE_FIXTURE
    (void)fd; return nx_mmce_fixture(q);
#else
    for(n=0;n<100;n++) {
        result=ioctl(fd,NX_MMCE_IOCTL,q);
        if(result==0) {
            if(q->result<0)fprintf(stderr,"MMCE operation %u (%s, cursor %u) returned %d\n",
                                  q->operation,q->path,q->cursor,q->result);
            return q->result;
        }
        /* A completed bind can still return no server during registration.
         * ENODEV occurs before a directory operation was issued. */
        if(errno!=EAGAIN&&errno!=EINTR&&errno!=ENODEV)break;
        usleep(10000);
    }
    fprintf(stderr,"MMCE ioctl %u (%s, cursor %u): %s\n",q->operation,q->path,q->cursor,strerror(errno));
    return -1;
#endif
}

int nx_mmce_pread(int fd,const char *relative,uint64_t offset,void *data,size_t bytes)
{
    struct nx_mmce_browse q;
    size_t length=strlen(relative),part;
    unsigned char *dst=data;
    if(length+1>=255)return -1;
    while(bytes) {
        part=bytes>sizeof(q.data)?sizeof(q.data):bytes;
        memset(&q,0,sizeof(q));q.operation=NX_MMCE_PREAD;q.path[0]='/';
        memcpy(q.path+1,relative,length+1);
        q.offset_lo=(unsigned)offset;q.offset_hi=(unsigned)(offset>>32);q.count=part;
        if(transact(fd,&q)!=(int)part)return -1;
        memcpy(dst,q.data,part);dst+=part;offset+=part;bytes-=part;
    }
    return 0;
}

/* Process one complete directory before opening the next so the firmware
 * holds at most one iterator. Transport errors abort the entire observation. */
int nx_mmce_walk(int fd,nx_exfat_visitor visitor,void *context)
{
    struct nx_mmce_browse q;
    struct nx_exfat_file file;
    char (*dirs)[256]=calloc(1024,256),relative[256];
    unsigned int head=0,tail=1,cursor,entries=0;
    int ok=0,rv,closed,system_folder=0;
    if(!dirs)return -1;
    while(head<tail) {
        const char *dir=dirs[head++];
        size_t prefix=strlen(dir),length;
        memset(&q,0,sizeof(q));q.operation=NX_MMCE_DIR_OPEN;
        q.path[0]='/';memcpy(q.path+1,dir,prefix+1);
        if(transact(fd,&q)<0)goto done;
        cursor=q.cursor;
        for(;;) {
            memset(&q,0,sizeof(q));q.operation=NX_MMCE_DIR_NEXT;q.cursor=cursor;
            rv=transact(fd,&q);
            if(rv<=0)break;
            if(++entries>65536||!memchr(q.path,0,sizeof(q.path))){rv=-1;break;}
            if(!strcmp(q.path,".")||!strcmp(q.path,".."))continue;
            if(!*q.path||strchr(q.path,'/')||strchr(q.path,'\\')){rv=-1;break;}
            if(!prefix&&!strcasecmp(q.path,"PSBBN")&&(q.mode&0xf000u)==0x1000u)system_folder=1;
            if(!prefix && (strcasecmp(q.path,"CD")&&strcasecmp(q.path,"DVD")))continue;
            length=strlen(q.path);
            if(length+prefix+(prefix?1:0)>253){rv=-1;break;}
            memcpy(relative,dir,prefix);
            if(prefix)relative[prefix]='/';
            memcpy(relative+prefix+(prefix?1:0),q.path,length+1);
            if((q.mode&0xf000u)==0x1000u) {
                if(tail==1024){rv=-1;break;}
                strcpy(dirs[tail++],relative);
            } else if(prefix) {
                memset(&file,0,sizeof(file));
                file.length=file.valid_length=((uint64_t)q.size_hi<<32)|q.size_lo;
                memcpy(&file.modified_token,q.modified,8);
                if(visitor(context,relative,&file)){rv=-1;break;}
            }
        }
        memset(&q,0,sizeof(q));q.operation=NX_MMCE_DIR_CLOSE;q.cursor=cursor;
        closed=transact(fd,&q);
        if(rv<0||closed<0)goto done;
        /* The resident bridge is bound to the boot card. A confirmed media
         * directory is enough to continue when the system folder is omitted
         * from the listing. Refuse an unidentified empty root. */
        if(!prefix&&!system_folder&&tail==1) {
            fprintf(stderr,"MMCE root has no identifiable system or game directory\n");
            goto done;
        }
    }
    ok=1;
done:
    free(dirs);return ok?0:-1;
}
