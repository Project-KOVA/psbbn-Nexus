/* SPDX-License-Identifier: MIT. No allocation, filesystem writes or device I/O. */
#include "nexus_vmc_exfat.h"
#include "nexus_exfat.h"
#include "nexus_vmc_fixed.h"
#include <string.h>

struct nxvx_adapter {
    struct nx_reader backing;
    nxvx_owner owner;
    struct nx_exfat volume;
    struct nx_exfat_file file;
    nxv_u32 map[NXV_IMAGE64_BYTES/4096],count,built,current;
    char path[260];
    int status,held,found;
};
typedef char nxvx_fits[(sizeof(nxvx_adapter)<=NXVX_WORKSPACE)?1:-1];
static int failed(nxvx_adapter *a,int status) { a->status=status; return status; }
static nxv_u32 le32(const unsigned char *p) {
    return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);
}
static int guard(nxvx_adapter *a) {
    int r;
    if(a->status<0) return a->status;
    if(a->owner.canceled && a->owner.canceled(a->owner.context)) return failed(a,NXV_CANCELED);
    r=a->owner.live(a->owner.context,a->owner.cookie);
    return r==1?NXV_OK:failed(a,r==0?NXV_STALE:NXV_IO);
}
static int backing_read(void *context,uint64_t at,void *out,size_t bytes) {
    nxvx_adapter *a=(nxvx_adapter *)context; int r;
    if(guard(a)!=NXV_OK) return -1;
    if(at>a->backing.size || bytes>a->backing.size-at) { failed(a,NXV_CORRUPT); return -1; }
    r=a->backing.read_at(a->backing.context,at,out,bytes);
    if(guard(a)!=NXV_OK) { memset(out,0,bytes); return -1; }
    if(r) { memset(out,0,bytes); failed(a,NXV_IO); return -1; }
    return 0;
}
static int translate(nxvx_adapter *a,int r) {
    if(a->status<0) return a->status;
    return failed(a,r==NX_EX_IO?NXV_IO:r==NX_EX_LIMIT?NXV_LIMIT:
                    r==NX_EX_UNSUPPORTED?NXV_UNSUPPORTED:NXV_CORRUPT);
}
static int equal_ascii(const char *a,const char *b) {
    unsigned int x,y;
    do {
        x=(unsigned char)*a++; y=(unsigned char)*b++;
        if(x>='a' && x<='z') x-=32;
        if(y>='a' && y<='z') y-=32;
        if(x!=y) return 0;
    } while(x);
    return 1;
}
static int candidate(void *context,const char *path,const struct nx_exfat_file *file) {
    nxvx_adapter *a=(nxvx_adapter *)context;
    if(!equal_ascii(path,a->path)) return NX_EX_OK;
    if(a->found++) return NX_EX_BAD;
    a->file=*file; return NX_EX_OK;
}
size_t nxvx_workspace_bytes(void) { return sizeof(nxvx_adapter); }
static int open_path(nxvx_workspace *work,const struct nx_reader *input,nxv_u64 offset,nxv_u64 length,
                     const char *folder,const char *path,nxv_u64 size,const nxvx_owner *owner,nxvx_adapter **out) {
    nxvx_adapter *a; struct nx_reader guarded; int r;
    if(!out) return NXV_ARGUMENT;
    *out=0;
    if(!work || !input || !input->read_at || !owner || !owner->cookie ||
       !owner->live || !owner->release) return NXV_ARGUMENT;
    a=(nxvx_adapter *)work; memset(a,0,sizeof(*a)); a->backing=*input; a->owner=*owner;
    a->status=NXV_MORE;
    strcpy(a->path,path);
    if(guard(a)!=NXV_OK) return a->status;
    guarded.context=a; guarded.size=input->size; guarded.read_at=backing_read;
    r=nx_exfat_open(&a->volume,&guarded,offset,length);
    if(r) return translate(a,r);
    if(a->volume.cluster_bytes<4096) return failed(a,NXV_UNSUPPORTED);
    r=nx_exfat_walk_under(&a->volume,folder,candidate,a);
    if(r) return translate(a,r);
    if(!a->found) return failed(a,NXV_END);
    if(a->file.directory || a->file.root || (size?a->file.length!=size:
       a->file.length!=NXV_IMAGE_BYTES && a->file.length!=NXV_IMAGE64_BYTES) ||
       a->file.valid_length!=a->file.length) return failed(a,NXV_UNSUPPORTED);
    a->count=(nxv_u32)((a->file.length-1)/a->volume.cluster_bytes+1);
    a->current=a->file.cluster;
    if(guard(a)!=NXV_OK) return a->status;
    a->held=1; *out=a; return NXV_MORE;
}
int nxvx_open(nxvx_workspace *work,const struct nx_reader *input,nxv_u64 offset,nxv_u64 length,
              const char *name,const nxvx_owner *owner,nxvx_adapter **out) {
    char path[260]; unsigned int n;
    if(!out) return NXV_ARGUMENT;
    *out=0;
    if(!name) return NXV_ARGUMENT;
    for(n=0;n<255 && name[n];n++) {
        unsigned char c=(unsigned char)name[n];
        if(c<32 || c>126 || c=='/' || c=='\\' || c==':' || c=='*' || c=='?' ||
           c=='"' || c=='<' || c=='>' || c=='|') return NXV_ARGUMENT;
    }
    if(!n || n==255 || name[n-1]==' ' || name[n-1]=='.') return NXV_ARGUMENT;
    memcpy(path,"VMC/",4); memcpy(path+4,name,n+1);
    return open_path(work,input,offset,length,"VMC",path,0,owner,out);
}
int nxvx_open_fixed(nxvx_workspace *work,const struct nx_reader *input,nxv_u64 offset,nxv_u64 length,
                    unsigned int slot,const nxvx_owner *owner,nxvx_adapter **out) {
    static const char *const paths[]=NXV_FIXED_PATHS("");
    if(!out) return NXV_ARGUMENT;
    *out=0;
    if(slot>=NXV_FIXED_COUNT) return NXV_ARGUMENT;
    return open_path(work,input,offset,length,slot<2?"VMC":"POPS/CARDS/NX_SHARED",paths[slot]+1,
                     slot<2?NXV_IMAGE64_BYTES:NXV_PS1_IMAGE_BYTES,owner,out);
}
int nxvx_step(nxvx_adapter *a,unsigned int units) {
    unsigned int u; int r;
    if(!a || !units || units>64) return NXV_ARGUMENT;
    if(!a->held) return NXV_STALE;
    if(guard(a)!=NXV_OK) return a->status;
    if(a->status==NXV_OK) return NXV_OK;
    for(u=0;u<units && a->built<a->count;u++) {
        unsigned char bit,raw[4]; nxv_u32 next,current=a->current;
        nxv_u64 physical;
        if(current<2 || current-2>=a->volume.clusters) return failed(a,NXV_CORRUPT);
        r=nx_exfat_read(&a->volume,&a->volume.bitmap,(current-2)/8,&bit,1);
        if(r) return translate(a,r);
        if(!(bit&(1u<<((current-2)%8)))) return failed(a,NXV_CORRUPT);
        a->map[a->built++]=current;
        if(a->file.contiguous) { a->current=current+1; continue; }
        physical=a->volume.offset+(nxv_u64)a->volume.fat_sector*a->volume.sector+(nxv_u64)current*4;
        if(backing_read(a,physical,raw,4)) return a->status;
        next=le32(raw);
        if(a->built==a->count) {
            /* Repeated clusters form a cycle and cannot reach this terminator. */
            if(next<0xfffffff8u) return failed(a,NXV_CORRUPT);
        } else {
            if(next<2 || next-2>=a->volume.clusters) return failed(a,NXV_CORRUPT);
            a->current=next;
        }
    }
    if(guard(a)!=NXV_OK) return a->status;
    if(a->built==a->count) a->status=NXV_OK;
    return a->status;
}
static int unchanged(void *context) {
    nxvx_adapter *a=(nxvx_adapter *)context;
    if(!a->held) return 0;
    if(guard(a)==NXV_OK) return 1;
    return a->status==NXV_STALE || a->status==NXV_CANCELED?0:-1;
}
static int canceled(void *context) {
    nxvx_adapter *a=(nxvx_adapter *)context;
    return a->status==NXV_CANCELED || (a->owner.canceled && a->held && a->owner.canceled(a->owner.context));
}
static int card_read(void *context,nxv_u64 offset,void *out,nxv_u32 bytes) {
    nxvx_adapter *a=(nxvx_adapter *)context; nxv_u32 done=0;
    if(!a->held || a->status!=NXV_OK || guard(a)!=NXV_OK || bytes>4096 ||
       offset>a->file.length || bytes>a->file.length-offset) return -1;
    while(done<bytes) {
        nxv_u64 at=offset+done,inside=at%a->volume.cluster_bytes,physical;
        nxv_u32 part=bytes-done,index=(nxv_u32)(at/a->volume.cluster_bytes);
        if(part>a->volume.cluster_bytes-inside) part=(nxv_u32)(a->volume.cluster_bytes-inside);
        physical=a->volume.offset+(nxv_u64)a->volume.heap_sector*a->volume.sector+
                 (nxv_u64)(a->map[index]-2)*a->volume.cluster_bytes+inside;
        if(backing_read(a,physical,(unsigned char *)out+done,part)) { memset(out,0,bytes); return -1; }
        done+=part;
    }
    return (int)bytes;
}
int nxvx_source(nxvx_adapter *a,nxv_source *out) {
    if(!a || !out) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    if(!a->held) return NXV_STALE;
    if(guard(a)!=NXV_OK) return a->status;
    if(a->status!=NXV_OK) return NXV_NOT_READY;
    out->context=a; out->bytes=a->file.length; out->read=card_read;
    out->unchanged=unchanged; out->canceled=canceled; return NXV_OK;
}
void nxvx_close(void *context) {
    nxvx_adapter *a=(nxvx_adapter *)context;
    if(!a || !a->held) return;
    a->held=0; a->status=NXV_STALE;
    a->owner.release(a->owner.context,a->owner.cookie);
}
