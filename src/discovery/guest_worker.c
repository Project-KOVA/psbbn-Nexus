/* SPDX-License-Identifier: MIT
 * Old-Linux fixture and read-only block-device scanner. No game execution.
 * Parent directories are owned/trusted; no concurrently writable volume owner.
 */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "nexus_layout.h"
#include "nexus_exfat.h"
#include "nexus_old_linux.h"
#include "nexus_guest_budget.h"
#ifdef NX_WITH_BLOCK
#include "nexus_block.h"
#endif
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t cancelled;
static char report[4096];static unsigned used;
static unsigned long stack_base,stack_sample_peak;
static int block_mode;
static int diagnostic_hold;
static uint64_t source_capacity;
static unsigned tail_read_ok,tail_first_word,tail_match,read_errno;
static unsigned layout_status=99,volume_status=99;
struct pass_result {
    unsigned count,discovered,headers,published,recovered;
    uint64_t generation,probed,volume_reads;
};
static void cancel_scan(int number){(void)number;cancelled=1;}
static void stack_sample(void)
{
    volatile unsigned char marker;unsigned long at=(unsigned long)&marker;
    unsigned long depth=at<stack_base?stack_base-at:0;
    if(depth>stack_sample_peak)stack_sample_peak=depth;
}
static int metadata(int fd,struct nx_linux_metadata *m)
{
    if(nx_linux_fstat64_metadata(fd,m)||!S_ISREG(m->mode))return -1;
    return 0;
}
static int same(const struct nx_linux_metadata *a,const struct nx_linux_metadata *b)
{
    return a->size==b->size&&a->inode==b->inode&&a->device==b->device&&a->mode==b->mode&&a->mtime==b->mtime&&a->ctime==b->ctime;
}
#ifdef NX_WITH_BLOCK
static const char *block_path="/dev/hda";
static unsigned block_rdevice=0x0300u;

static int source_metadata(int fd,struct nx_linux_metadata *m)
{
    if(!block_mode)return metadata(fd,m);
    if(nx_linux_fstat64_metadata(fd,m)||!S_ISBLK(m->mode)||m->rdevice!=block_rdevice||
       nx_linux_block_capacity(fd,&m->size))return -1;
    return 0;
}
struct block_source {int fd;uint64_t size;};
#endif
static int read_at(void *context,uint64_t offset,void *buffer,size_t size)
{
    int fd=*(int *)context;size_t done=0;stack_sample();
    if(offset>INT64_MAX||size>(uint64_t)INT64_MAX-offset)return -1;
    while(done<size) {
        ssize_t n=pread64(fd,(char *)buffer+done,size-done,(off64_t)(offset+done));
        if(n<0&&errno==EINTR&&!cancelled)continue;
        if(n<=0||cancelled){read_errno=(unsigned)errno;return -1;}
        done+=(size_t)n;
    }
    return 0;
}
#ifdef NX_WITH_BLOCK
static int block_read(void *opaque,uint64_t at,void *data,size_t bytes)
{
    struct block_source *s=opaque;
    if(nx_block_range(s->size,at,bytes))return -1;
    return read_at(&s->fd,at,data,bytes);
}
#endif
static int load(const char *path,struct nx_catalog *catalog)
{
    int fd,result=-1;struct nx_linux_metadata before,after;unsigned char *data=NULL;
    fd=open64(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?1:-1;
    if(metadata(fd,&before)||before.size<64||before.size>NX_MAX_CATALOG_BYTES)goto end;
    data=malloc((size_t)before.size);if(!data)goto end;
    if(read_at(&fd,0,data,(size_t)before.size)||metadata(fd,&after)||!same(&before,&after))goto end;
    result=nx_catalog_decode(data,(size_t)before.size,catalog);
end:
    free(data);close(fd);return result;
}
static int publish(const char *name,const unsigned char *data,size_t size)
{
    char temp[1024],parent[1024],*slash;int fd=-1,dir=-1,result=-1;size_t done=0;
    if(snprintf(temp,sizeof(temp),"%s.tmp.XXXXXX",name)>=(int)sizeof(temp)||strlen(name)>=sizeof(parent))return -1;
    strcpy(parent,name);slash=strrchr(parent,'/');
    if(slash){if(slash==parent)slash[1]=0;else *slash=0;}else strcpy(parent,".");
    dir=open(parent,O_RDONLY|O_DIRECTORY);if(dir<0)return -1;
    fd=mkstemp(temp);if(fd<0)goto end;
    if(fchmod(fd,0644))goto end;
    while(done<size) {
        ssize_t n=write(fd,data+done,size-done);
        if(n<0&&errno==EINTR&&!cancelled)continue;
        if(n<=0||cancelled)goto end;
        done+=(size_t)n;
    }
    if(fsync(fd))goto end;
    if(close(fd)){fd=-1;goto end;}fd=-1;
    if(rename(temp,name)||fsync(dir))goto end;
    result=0;
end:
    if(fd>=0)close(fd);
    if(result)unlink(temp);
    close(dir);return result;
}
struct image_scan {struct nx_scan core;struct nx_exfat *volume;};
struct image_probe {struct nx_exfat *volume;const struct nx_exfat_file *file;};
static int file_read(void *opaque,uint64_t offset,void *data,size_t size)
{
    struct image_probe *p=opaque;
    return cancelled||nx_exfat_read(p->volume,p->file,offset,data,size)!=NX_EX_OK;
}
static int probe(void *opaque,struct nx_iso_info *info,int *stable)
{
    struct image_probe *p=opaque;struct nx_reader reader;
    if(p->file->valid_length<p->file->length){*stable=0;return NX_ISO_IO;}
    reader.context=p;reader.size=p->file->length;reader.read_at=file_read;
    return nx_iso_probe(&reader,info);
}
static int candidate(void *opaque,const char *relative,const struct nx_exfat_file *file)
{
    struct image_scan *s=opaque;struct image_probe p;const char *name=strrchr(relative,'/');
    char title[NX_TITLE_BYTES];size_t length;stack_sample();
    if(cancelled)return NX_EX_IO;
    name=name?name+1:relative;length=strlen(name);
    if(name[0]=='.'||length<=4||strcasecmp(name+length-4,".iso"))return NX_EX_OK;
    if(length-4>=sizeof(title))return NX_EX_LIMIT;
    memcpy(title,name,length-4);title[length-4]=0;p.volume=s->volume;p.file=file;
    return nx_scan_observe(&s->core,relative,title,file->length,
        file->modified_token|(file->valid_length<file->length?(UINT64_C(1)<<63):0),probe,&p)?NX_EX_BAD:NX_EX_OK;
}
static int scan(const char *image,const char *output,const char *label,struct pass_result *summary)
{
    struct nx_catalog old={0},next={0};struct nx_linux_metadata before,after;
    struct nx_reader reader;struct nx_hybrid_layout layout;struct nx_exfat volume;struct image_scan s;
    char source[NX_SOURCE_BYTES],backup[1024],lock_path[1024];
    int fd=-1,lock=-1,status,result=1,initial=0;unsigned i;
    unsigned char *encoded=NULL,*old_encoded=NULL;size_t size=0,old_size=0;
#ifdef NX_WITH_BLOCK
    struct block_source device;
#endif
    memset(summary,0,sizeof(*summary));
    if(!*label||strlen(label)>24||!nx_utf8(label,25)||strchr(label,'@'))goto end;
#ifdef NX_WITH_BLOCK
    if(block_mode&&strcmp(image,block_path))goto end;
#endif
    fd=open64(image,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
#ifdef NX_WITH_BLOCK
    if(fd<0||source_metadata(fd,&before))goto end;
#else
    if(fd<0||metadata(fd,&before))goto end;
#endif
    source_capacity=before.size;
    reader.context=&fd;reader.size=before.size;reader.read_at=read_at;
#ifdef NX_WITH_BLOCK
    if(block_mode) {
        device.fd=fd;device.size=before.size;reader.context=&device;reader.read_at=block_read;
    }
    if(block_mode&&diagnostic_hold) {
        unsigned char tail[512];
        if(before.size<8192)goto end;
        /* Interior known-data check. The exact final-page read is a separate
         * recorded emulator diagnostic, not silently certified by this scan. */
        tail_read_ok=block_read(&device,before.size-8192,tail,512)==0;
        if(tail_read_ok) {
            tail_first_word=(unsigned)tail[0]|(unsigned)tail[1]<<8|(unsigned)tail[2]<<16|(unsigned)tail[3]<<24;
            tail_match=memcmp(tail,"NEXUS-BLOCK-END",15)==0;
        }
        if(!block_read(&device,before.size-511,tail,512))goto end;
    }
#endif
    layout_status=(unsigned)nx_hybrid_layout(&reader,&layout);if(layout_status)goto end;
    volume_status=(unsigned)nx_exfat_open(&volume,&reader,layout.exfat_offset,layout.exfat_length);if(volume_status)goto end;
    if(snprintf(source,sizeof(source),"%s@%08x:%llx",label,volume.serial,(unsigned long long)layout.exfat_offset)>=(int)sizeof(source)||
       snprintf(backup,sizeof(backup),"%s.prev",output)>=(int)sizeof(backup)||
       snprintf(lock_path,sizeof(lock_path),"%s.lock",output)>=(int)sizeof(lock_path))goto end;
    lock=open(lock_path,O_CREAT|O_RDWR|O_NOFOLLOW|O_NONBLOCK,0600);
    if(lock<0||metadata(lock,&after)||flock(lock,LOCK_EX|LOCK_NB))goto end;
    status=load(output,&old);
    if(status) {
        int prior=load(backup,&old);
        if(!prior)summary->recovered=1;
        else if(status==1&&prior==1){strcpy(old.source,source);old.next_id=1;initial=1;}
        else goto end;
    }
    if(strcmp(old.source,source)||old.generation==UINT64_MAX)goto end;
    next=old;next.records=calloc(NX_MAX_RECORDS,sizeof(*next.records));if(!next.records)goto end;
    if(old.count)memcpy(next.records,old.records,(size_t)old.count*sizeof(*old.records));
    nx_scan_init(&s.core,&next);s.volume=&volume;
    if(nx_exfat_walk(&volume,candidate,&s)||cancelled)goto end;
#ifdef NX_WITH_BLOCK
    if(source_metadata(fd,&after)||!same(&before,&after))goto end;
#else
    if(metadata(fd,&after)||!same(&before,&after))goto end;
#endif
    nx_scan_finish(&s.core);
    if(initial||summary->recovered||next.count!=old.count||next.next_id!=old.next_id||
       (next.count&&memcmp(next.records,old.records,(size_t)next.count*sizeof(*next.records)))) {
        next.generation=old.generation+1;
        if(nx_catalog_encode(&next,&encoded,&size)||nx_catalog_encode(&old,&old_encoded,&old_size)||cancelled||
           publish(backup,old_encoded,old_size)||cancelled||publish(output,encoded,size))goto end;
        summary->published=1;
    }
    summary->count=next.count;summary->headers=layout.apa_headers;summary->generation=next.generation;
    summary->probed=s.core.probed;summary->volume_reads=volume.io_bytes;
    for(i=0;i<next.count;i++)if(next.records[i].state==NX_DISCOVERED)summary->discovered++;
    result=0;
end:
    if(fd>=0)close(fd);
    if(lock>=0)close(lock);
    free(encoded);free(old_encoded);nx_catalog_free(&next);nx_catalog_free(&old);return result;
}
static void text(const char *s){while(*s&&used<sizeof(report))report[used++]=*s++;}
static void number(uint64_t n)
{char digits[24];unsigned count=0;do{digits[count++]=(char)('0'+n%10);n/=10;}while(n);while(count)report[used++]=digits[--count];}
static void field(const char *name,uint64_t value){text(",\"");text(name);text("\":");number(value);}
int main(int argc,char **argv)
{
    struct rlimit limit;volatile unsigned char anchor;unsigned pass,passes;int result=0;
    struct pass_result summary;stack_base=(unsigned long)&anchor;
    if(argc!=4&&argc!=5)return 2;
    if(argc==5) {
        if(!strcmp(argv[4],"hold"))diagnostic_hold=1;
        else {
#ifdef NX_WITH_BLOCK
            if(!strcmp(argv[4],"mmce-internal")) {
                block_path="/dev/hdc";
                block_rdevice=0x1600u;
            } else if(strcmp(argv[4],"block")&&strcmp(argv[4],"block-hold"))return 2;
            block_mode=1;diagnostic_hold=!strcmp(argv[4],"block-hold");
#else
            return 2;
#endif
        }
    }
    passes=diagnostic_hold?3:1;
    limit.rlim_cur=NX_GUEST_STACK_LIMIT;limit.rlim_max=NX_GUEST_STACK_LIMIT;
#ifndef NX_WORKER_HOST_CHECK
    if(setrlimit(RLIMIT_STACK,&limit))return 3;
#else
    (void)limit; /* ASan runtime needs its own host stack; target enforces limit. */
#endif
    signal(SIGINT,cancel_scan);signal(SIGTERM,cancel_scan);
    text("{\"passes\":[");
    for(pass=0;pass<passes;pass++) {
        int status=scan(argv[1],argv[2],argv[3],&summary);
        if(pass)text(",");
        text("{\"ok\":");text(status?"false":"true");
        field("generation",summary.generation);field("count",summary.count);field("discovered",summary.discovered);
        field("headers",summary.headers);field("probed",summary.probed);field("volume_bytes_read",summary.volume_reads);
        field("published",summary.published);field("recovered",summary.recovered);text("}");
        if(status){result=1;break;}
    }
    text("]");field("record_limit",NX_MAX_RECORDS);field("heap_limit",NX_GUEST_HEAP_LIMIT);
    field("block_mode",(unsigned)block_mode);field("source_capacity",source_capacity);
    if(block_mode&&diagnostic_hold){field("sample_offset",source_capacity-8192);field("sample_read_ok",tail_read_ok);field("sample_match",tail_match);field("sample_word",tail_first_word);}
    field("read_errno",read_errno);field("layout_status",layout_status);field("volume_status",volume_status);
    field("heap_peak",nx_guest_heap_peak);field("heap_remaining",nx_guest_heap_used);
    field("stack_limit",NX_GUEST_STACK_LIMIT);field("stack_sample_peak",stack_sample_peak);
    text(",\"launchable\":false}\n");
    if(write(1,report,used)!=(ssize_t)used)return 4;
    fsync(1);
    if(diagnostic_hold) {
        /* The diagnostic stays resident for debugger readback. Closing its log
         * releases old EXT2's open-file preallocation before the guest stops. */
        close(1);close(2);sync();
        while(!cancelled)pause();
    }
    return result||nx_guest_heap_used?1:0;
}
