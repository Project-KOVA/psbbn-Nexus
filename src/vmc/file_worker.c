/* SPDX-License-Identifier: MIT. Dedicated process; owns signals/lease/source. */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "nexus_vmc_exfat.h"
#include "nexus_vmc_session.h"
#include "nexus_vmc_icon.h"
#include "nexus_vmc_wire.h"
#include "nexus_old_linux.h"
#include "nexus_vmc_fixed.h"
#ifndef NXVW_HOST
#include "nexus_layout.h"
#include "nexus_vmc_create_console.h"
#include "internal_device.h"
#endif
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <string.h>

/* Verified against retained Linux 2.4.17_ps2 include/linux/fcntl.h. */
#ifndef F_SETLEASE
#define F_SETLEASE 1024
#define F_GETLEASE 1025
#endif
static nxvx_workspace source_work;
static nxvb_workspace session_work;
static nxvi_workspace icon_work;
static volatile sig_atomic_t lease_broken,canceled;
static struct {
    int fd,leased,internal,locks[4];
    nxv_u64 tag,limit;
    struct nx_linux_metadata before;
} owner;
static nxvx_adapter *adapter;
static nxvb_session *session;
static int output_incomplete;

static void stop_signal(int sig) {
    if(sig==SIGIO) lease_broken=1;
    else canceled=1;
}
static nxv_u32 u32(const unsigned char *p) {
    return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);
}
static void put32(unsigned char *p,nxv_u32 n) {
    p[0]=(unsigned char)n;p[1]=(unsigned char)(n>>8);p[2]=(unsigned char)(n>>16);p[3]=(unsigned char)(n>>24);
}
static int metadata(int fd,struct nx_linux_metadata *out) {
#ifdef NXVW_HOST
    struct stat st;
    if(fstat(fd,&st)) return -1;
    memset(out,0,sizeof(*out)); out->size=(nxv_u64)st.st_size; out->inode=(nxv_u64)st.st_ino;
    out->device=(unsigned int)st.st_dev;out->mode=(unsigned int)st.st_mode;
    out->mtime=(unsigned int)st.st_mtime;out->ctime=(unsigned int)st.st_ctime;
    out->rdevice=(unsigned int)st.st_rdev;return 0;
#else
    return nx_linux_fstat64_metadata(fd,out);
#endif
}
/* SIGIO is owned by this process, never the dashboard. F_GETLEASE is also
 * checked at each real read and publication boundary, including forced breaks. */
static int fence(void) {
    struct nx_linux_metadata now;
    if(canceled) return NXV_CANCELED;
    if(lease_broken || !owner.leased || owner.fd<0) return NXV_STALE;
    if(!owner.internal && fcntl(owner.fd,F_GETLEASE)!=F_WRLCK) { lease_broken=1;return NXV_STALE; }
    if(metadata(owner.fd,&now)) return NXV_IO;
    if(now.size!=owner.before.size || now.inode!=owner.before.inode || now.device!=owner.before.device ||
       now.mode!=owner.before.mode || now.mtime!=owner.before.mtime || now.ctime!=owner.before.ctime)
        { lease_broken=1;return NXV_STALE; }
    return NXV_OK;
}
static int checked_step(int result) {
    int status=fence();return status==NXV_OK?result:status;
}
static int owner_live(void *context,nxv_u64 cookie) {
    (void)context;
    /* No other code closes/reassigns this descriptor; the signal is sticky.
     * The expensive fence is at actual I/O, step and publication boundaries. */
    return owner.leased && cookie==owner.tag && !lease_broken && !canceled;
}
static int owner_canceled(void *context) { (void)context;return canceled!=0; }
static void owner_release(void *context,nxv_u64 cookie) {
    unsigned int i;
    (void)context;
    if(cookie!=owner.tag || owner.fd<0) return;
    if(owner.internal) for(i=0;i<4;++i) close(owner.locks[i]);
    else if(owner.leased) fcntl(owner.fd,F_SETLEASE,F_UNLCK);
    owner.leased=0;close(owner.fd);owner.fd=-1;
}
static int backing_read(void *context,uint64_t offset,void *out,size_t bytes) {
    size_t done=0;(void)context;
    if(offset>owner.limit || bytes>owner.limit-offset || bytes>4096 || fence()!=NXV_OK) return -1;
    while(done<bytes) {
        ssize_t n=pread64(owner.fd,(unsigned char *)out+done,bytes-done,(off64_t)(offset+done));
        if(n<0 && errno==EINTR && fence()==NXV_OK) continue;
        if(n<=0) { memset(out,0,bytes);return -1; }
        done+=(size_t)n;
    }
    if(fence()!=NXV_OK) { memset(out,0,bytes);return -1; }
    return 0;
}
static int exact_read(void *out,size_t bytes) {
    size_t done=0;
    while(done<bytes) {
        ssize_t n;
        if(fence()!=NXV_OK) return -1;
        n=read(STDIN_FILENO,(unsigned char *)out+done,bytes-done);
        if(n<0 && errno==EINTR && fence()==NXV_OK) continue;
        if(n<=0) return -1;
        done+=(size_t)n;
    }
    return fence()==NXV_OK?0:-1;
}
static int exact_write(const void *data,size_t bytes,int check_owner) {
    size_t done=0;
    while(done<bytes) {
        ssize_t n;
        if(check_owner && fence()!=NXV_OK) return -1;
        if(canceled && check_owner) return -1;
        n=write(STDOUT_FILENO,(const unsigned char *)data+done,bytes-done);
        if(n<0 && errno==EINTR && (!check_owner || fence()==NXV_OK)) continue;
        if(n<=0) return -1;
        done+=(size_t)n;
    }
    return check_owner && fence()!=NXV_OK?-1:0;
}
static int header(unsigned int type,nxv_u32 request,nxv_u32 index,int status,nxv_u32 bytes,int check_owner) {
    unsigned char h[NXVW_HEADER_BYTES];memset(h,0,sizeof(h));
    put32(h,NXVW_MAGIC);put32(h+4,NXVW_VERSION);put32(h+8,type);
    put32(h+12,(nxv_u32)owner.tag);put32(h+16,(nxv_u32)(owner.tag>>32));
    put32(h+20,request);put32(h+24,index);put32(h+28,(nxv_u32)status);put32(h+32,bytes);
    output_incomplete=1;
    if(exact_write(h,sizeof(h),check_owner))return -1;
    if(!bytes)output_incomplete=0;
    return 0;
}
static void save_bytes(unsigned char *out,const nxv_save *save) {
    memset(out,0,NXVW_SAVE_BYTES);memcpy(out,save->entry.name,33);
    put32(out+36,save->entry.mode);put32(out+40,save->entry.attributes);
    memcpy(out+44,save->entry.created,8);memcpy(out+52,save->entry.modified,8);
    put32(out+60,save->file_count);put32(out+64,save->logical_bytes);
    put32(out+68,save->allocated_clusters);put32(out+72,save->entry.length);
}
static int emit_save(unsigned int type,nxv_u32 request,nxv_u32 index,const nxv_save *save) {
    unsigned char data[NXVW_SAVE_BYTES];save_bytes(data,save);
    if(header(type,request,index,NXV_OK,sizeof(data),1) || exact_write(data,sizeof(data),1))return -1;
    output_incomplete=0;return 0;
}
static int number(const char *text,nxv_u64 *out) {
    nxv_u64 n=0;unsigned int count=0;
    while(*text) {
        unsigned int digit;
        if(*text<'0' || *text>'9' || ++count>20) return -1;
        digit=(unsigned int)(*text++-'0');
        if(n>(~(nxv_u64)0-digit)/10) return -1;
        n=n*10+digit;
    }
    if(!count) return -1;
    *out=n;return 0;
}
static int signals(void) {
    struct sigaction sa;
    memset(&sa,0,sizeof(sa));sa.sa_handler=stop_signal;sigemptyset(&sa.sa_mask);
    if(sigaction(SIGIO,&sa,0) || sigaction(SIGTERM,&sa,0) || sigaction(SIGINT,&sa,0)) return NXV_IO;
    sa.sa_handler=SIG_IGN;if(sigaction(SIGPIPE,&sa,0)) return NXV_IO;
    return NXV_OK;
}
static int open_owner(const char *path) {
    struct stat st;
    /* lstat is metadata-only; reject nonregular files before open. Parents are
     * trusted private preview directories; O_NOFOLLOW protects the final name. */
    if(path[0]!='/' || lstat(path,&st) || !S_ISREG(st.st_mode)) return NXV_UNSUPPORTED;
    owner.fd=open64(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(owner.fd<0) return NXV_IO;
    if(metadata(owner.fd,&owner.before) || !S_ISREG(owner.before.mode) ||
       fcntl(owner.fd,F_GETFL)<0 || (fcntl(owner.fd,F_GETFL)&O_ACCMODE)!=O_RDONLY ||
       fcntl(owner.fd,F_SETSIG,SIGIO)<0 || fcntl(owner.fd,F_SETLEASE,F_WRLCK)<0) return NXV_UNSUPPORTED;
    owner.leased=1;
    /* Capture identity AFTER acquiring the exclusive lease. The old kernel's
     * write-lease gate checks other inode/dentry references; never use RDLCK. */
    if(metadata(owner.fd,&owner.before)) return NXV_IO;
    owner.limit=owner.before.size;
    return fence();
}

#ifndef NXVW_HOST
static int open_internal(void)
{
    struct stat st;
    if(!expected_mounts()) return NXV_UNSUPPORTED;
    owner.fd=open64(NXV_FIXED_DEVICE,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(owner.fd<0 || metadata(owner.fd,&owner.before) || !S_ISBLK(owner.before.mode) ||
       owner.before.rdevice!= NX_MMCE_INTERNAL_RDEV || nx_linux_block_capacity(owner.fd,&owner.limit)) return NXV_IO;
    if(!take_internal_locks(owner.locks)) return NXV_STALE;
    owner.internal=owner.leased=1;
    if(lstat(NXVC_CREATE_JOURNAL,&st)==0 || errno!=ENOENT) return NXV_STALE;
    return fence();
}
#endif
static int release_job(nxvb_lease lease,int pending) {
    int r=nxvb_yield(session,lease);
    if(r!=NXV_OK) return r;
    /* All operations here are synchronous in this dedicated process. Returning
     * from the operation really retires it; no native worker flag is trusted. */
    return nxvb_joined(session,lease,pending);
}
static int initial_list(void) {
    nxvb_lease lease;nxv_card *card;nxv_info info;nxv_save save;nxv_u32 i;int r;
    unsigned char data[24];
    r=nxvb_acquire(session,NXVB_LIST,&lease);if(r!=NXV_OK)return r;
    r=nxvb_claim(session,lease,&card);if(r!=NXV_OK)return r;
    do{r=checked_step(nxv_step(card,8));}while(r==NXV_MORE);
    if(r==NXV_OK)r=nxv_get_info(card,&info);
    if(r==NXV_OK) {
        put32(data,info.image_bytes);put32(data+4,info.cluster_bytes);put32(data+8,info.structural_free_clusters);
        put32(data+12,info.sdk_model_free_clusters);put32(data+16,info.allocation_window_clusters);put32(data+20,info.save_count);
        if(header(NXVW_CARD,0,0,NXV_OK,sizeof(data),1) || exact_write(data,sizeof(data),1))r=NXV_IO;
        else output_incomplete=0;
        for(i=0;r==NXV_OK && i<info.save_count;i++) {
            r=nxv_get_save(card,i,&save);
            if(r==NXV_OK && emit_save(NXVW_ROW,0,i,&save))r=NXV_IO;
        }
    }
    if(release_job(lease,r==NXV_OK)!=NXV_OK && r==NXV_OK)r=NXV_STALE;
    if(r==NXV_OK)r=nxvb_publishable(session,lease);
    if(r==NXV_OK && header(NXVW_READY,0,0,NXV_OK,0,1))r=NXV_IO;
    if(r==NXV_OK)r=nxvb_consume(session,lease);
    return r;
}
static int request(unsigned int opcode,nxv_u32 serial,nxv_u32 index) {
    nxvb_lease lease;nxv_card *card;nxv_save save;nxvi_job *job=0;nxvi_icon icon;
    int r,payload_status=NXV_OK;unsigned char prefix[NXVW_ICON_PREFIX_BYTES];
    r=nxvb_acquire(session,opcode==NXVW_GET_INFO?NXVB_PROPERTY:NXVB_ICON,&lease);if(r!=NXV_OK)return r;
    r=nxvb_claim(session,lease,&card);if(r!=NXV_OK)return r;
    r=nxv_get_save(card,index,&save);
    if(r==NXV_OK && opcode==NXVW_GET_ICON) {
        r=nxvi_begin(&icon_work,card,save.reference,&job);
        while(r==NXV_MORE)r=checked_step(nxvi_step(job,8));
        if(r==NXV_OK || r==NXVI_FALLBACK) {payload_status=r;r=nxvi_result(job,&icon);if(r==payload_status)r=NXV_OK;}
    }
    if(release_job(lease,r==NXV_OK)!=NXV_OK && r==NXV_OK)r=NXV_STALE;
    if(r!=NXV_OK) {if(job)nxvi_cancel(job);return r;}
    r=nxvb_publishable(session,lease);if(r!=NXV_OK){if(job)nxvi_cancel(job);return r;}
    if(opcode==NXVW_GET_INFO) {
        if(emit_save(NXVW_INFO,serial,index,&save))r=NXV_IO;
    } else {
        nxv_u32 sys_bytes=icon.icon_sys?964u:0u;
        memset(prefix,0,sizeof(prefix));memcpy(prefix,icon.title_sjis,65);
        put32(prefix+68,icon.title_break);put32(prefix+72,icon.reason);put32(prefix+76,icon.model_bytes);
        put32(prefix+80,icon.decoded_model_bytes);put32(prefix+84,icon.texture_bytes);
        memcpy(prefix+88,icon.model_name,33);put32(prefix+124,sys_bytes);
        if(header(NXVW_ICON,serial,index,payload_status,(nxv_u32)sizeof(prefix)+sys_bytes+icon.model_bytes,1) ||
           exact_write(prefix,sizeof(prefix),1) || (sys_bytes && exact_write(icon.icon_sys,sys_bytes,1)) ||
           (icon.model_bytes && exact_write(icon.model,icon.model_bytes,1)))r=NXV_IO;
        else output_incomplete=0;
    }
    if(r==NXV_OK)r=nxvb_consume(session,lease);
    if(job)nxvi_cancel(job);
    return r;
}
int main(int argc,char **argv) {
    nxv_u64 offset,length,tag;struct nx_reader input;nxvx_owner binding;nxv_source source;
    nxv_u32 previous=0,serial=0,index=0;int r=NXV_ARGUMENT,result=2,closed=0;
    struct rlimit stack_limit;unsigned char command[NXVW_COMMAND_BYTES];
    owner.fd=-1;
    /* No shell parsing: source, partition bounds, card name and session only. */
    if(argc!=6 || number(argv[2],&offset) || number(argv[3],&length) || number(argv[5],&tag) || !tag) return 2;
    owner.tag=tag;
    stack_limit.rlim_cur=stack_limit.rlim_max=128u*1024u;
    if(setrlimit(RLIMIT_STACK,&stack_limit)) {r=NXV_LIMIT;goto done;}
    r=signals();if(r!=NXV_OK)goto done;
#ifndef NXVW_HOST
    if(!strcmp(argv[1],NXV_FIXED_DEVICE)) r=open_internal();
    else
#endif
    r=open_owner(argv[1]);if(r!=NXV_OK)goto done;
    input.context=0;input.size=owner.limit;input.read_at=backing_read;
    binding.context=0;binding.cookie=tag;binding.live=owner_live;binding.canceled=owner_canceled;binding.release=owner_release;
#ifndef NXVW_HOST
    if(owner.internal) {
        struct nx_hybrid_layout layout;
        if(strlen(argv[4])!=1 || argv[4][0]<'0' || argv[4][0]>='0'+NXV_FIXED_COUNT ||
           nx_hybrid_layout(&input,&layout)) {r=NXV_ARGUMENT;goto done;}
        r=nxvx_open_fixed(&source_work,&input,layout.exfat_offset,layout.exfat_length,
                         (unsigned int)(argv[4][0]-'0'),&binding,&adapter);
    } else
#endif
    r=nxvx_open(&source_work,&input,offset,length,argv[4],&binding,&adapter);
    while(r==NXV_MORE)r=checked_step(nxvx_step(adapter,64));
    if(r!=NXV_OK)goto done;
    r=nxvx_source(adapter,&source);if(r!=NXV_OK)goto done;
    session=nxvb_init(&session_work);r=nxvb_open(session,&source,tag,nxvx_close,adapter);
    if(r!=NXV_MORE)goto done;
    r=initial_list();if(r!=NXV_OK)goto done;
    for(;;) {
        unsigned int opcode;
        if(exact_read(command,sizeof(command))) {r=fence();if(r==NXV_OK)r=NXV_CANCELED;break;}
        serial=u32(command+12);index=u32(command+16);opcode=u32(command+8);
        if(u32(command)!=NXVW_COMMAND_MAGIC || u32(command+4)!=NXVW_VERSION || u32(command+20) ||
           !serial || serial<=previous || opcode<NXVW_GET_INFO || opcode>NXVW_CLOSE) {r=NXV_ARGUMENT;break;}
        previous=serial;
        if(opcode==NXVW_CLOSE) {
            if(index){r=NXV_ARGUMENT;break;}
            nxvb_retire(session);closed=1;r=NXV_OK;
            if(header(NXVW_CLOSED,serial,0,NXV_OK,0,0))r=NXV_IO;
            result=r==NXV_OK?0:2;break;
        }
        r=request(opcode,serial,index);if(r!=NXV_OK)break;
    }
done:
    if(lease_broken)r=NXV_STALE;
    else if(canceled)r=NXV_CANCELED;
    if(r!=NXV_OK && !closed && !output_incomplete) {
        int flags=fcntl(STDOUT_FILENO,F_GETFL);
        if(r>0)r=NXV_ARGUMENT;
        /* A canceled worker must not block while reporting into a full pipe. */
        if(flags>=0)fcntl(STDOUT_FILENO,F_SETFL,flags|O_NONBLOCK);
        header(NXVW_ERROR,serial,index,r,0,0);
    }
    if(session)nxvb_retire(session);
    if(adapter)nxvx_close(adapter);
    owner_release(0,owner.tag);
    return result;
}
