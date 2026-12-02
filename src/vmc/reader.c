/* Copyright (c) 2026 Danny Nunez. MIT. Independent read-only raw implementation.
 * On-disk layout reference: Ross Ridge / mymc (public domain).
 */
#include "nexus_vmc.h"
#include <string.h>

#define EOC 0xffffffffu
#define FREE 0x7fffffffu
#define NONE 0xffffffffu
typedef struct { nxv_u32 number; int valid; unsigned char data[1024]; } cache_slot;
typedef struct {
    nxv_u32 first, count, index, parent_first, parent_index, chain_current, chain_left;
    nxv_u32 hashes[512];
    nxv_u32 tokens[512];
    unsigned int seen;
    int validated, save;
} directory_frame;
typedef struct { nxv_save value; nxv_u32 first, count, root_index; } save_record;
typedef struct { int active; nxv_u32 serial, first, length; } file_handle;
struct nxv_card {
    nxv_source source;
    nxv_u64 tag;
    int status, phase, local_cancel;
    nxv_u32 origin, end, window, root, ifc, clusters, table_count, root_count;
    nxv_u32 tables[NXV_MAX_CLUSTERS/256], fat[NXV_MAX_CLUSTERS];
    unsigned char owned[NXV_MAX_CLUSTERS/8];
    cache_slot cache[8];
    unsigned int replacement, scan, depth;
    nxv_u32 operations, structural_free, sdk_free, saves, total_entries;
    directory_frame dirs[8];
    save_record save[256];
    file_handle handles[4];
    nxv_u32 serial;
    /* A file chain is validated cooperatively before parsing next entry. */
    nxv_u32 file_current, file_left;
    int pending_file, pending_owner;
};
typedef char nxv_fits_workspace[(sizeof(struct nxv_card)<=NXV_WORKSPACE)?1:-1];
typedef char nxv_u32_width[(sizeof(nxv_u32)==4)?1:-1];
typedef char nxv_u16_width[(sizeof(nxv_u16)==2)?1:-1];
static nxv_u32 u32(const unsigned char *p) {
    return (nxv_u32)p[0] | ((nxv_u32)p[1]<<8) | ((nxv_u32)p[2]<<16) | ((nxv_u32)p[3]<<24);
}
static nxv_u16 u16(const unsigned char *p) { return (nxv_u16)((unsigned)p[0]|((unsigned)p[1]<<8)); }
enum { PS1_SLOTS=15, PS1_FRAME=128, PS1_HEAD=0x51, PS1_MID=0x52, PS1_LAST=0x53 };
static int fail(nxv_card *c,int result) { c->status=result; return result; }
static int guard(nxv_card *c) {
    int value;
    if(c->status<0) return c->status;
    if(c->local_cancel || (c->source.canceled && c->source.canceled(c->source.context)))
        return fail(c,NXV_CANCELED);
    value=c->source.unchanged(c->source.context);
    if(value!=1) return fail(c,value==0?NXV_STALE:NXV_IO);
    return NXV_OK;
}
static int load(nxv_card *c,nxv_u32 number,const unsigned char **out) {
    unsigned int i; cache_slot *slot; int result;
    if(guard(c)!=NXV_OK) return c->status;
    if(number>=c->clusters) return fail(c,NXV_CORRUPT);
    for(i=0;i<8;i++) if(c->cache[i].valid && c->cache[i].number==number) {
        *out=c->cache[i].data; return NXV_OK;
    }
    slot=&c->cache[c->replacement++%8]; slot->valid=0;
    result=c->source.read(c->source.context,(nxv_u64)number*1024,slot->data,1024);
    if(guard(c)!=NXV_OK) return c->status;
    if(result!=1024) return fail(c,NXV_IO);
    slot->number=number; slot->valid=1; *out=slot->data; return NXV_OK;
}
static int entry_at(nxv_card *c,nxv_u32 first,nxv_u32 index,unsigned char *entry,nxv_u32 *token) {
    nxv_u32 skip=index/2, current=first; const unsigned char *data;
    if(index>=512) return fail(c,NXV_LIMIT);
    while(skip--) {
        if(current>=c->end || c->fat[current]==EOC || !(c->fat[current]&0x80000000u)) return fail(c,NXV_CORRUPT);
        current=c->fat[current]&FREE;
    }
    if(current>=c->end) return fail(c,NXV_CORRUPT);
    if(load(c,c->origin+current,&data)!=NXV_OK) return c->status;
    memcpy(entry,data+(index%2)*512,512);
    if(token) *token=current*2+index%2;
    return NXV_OK;
}
static int decode(nxv_card *c,const unsigned char *raw,nxv_entry *entry) {
    unsigned int n;
    memset(entry,0,sizeof(*entry)); entry->mode=u16(raw);
    entry->attributes=u32(raw+32); entry->length=u32(raw+4);
    memcpy(entry->created,raw+8,8); memcpy(entry->modified,raw+24,8);
    for(n=0;n<32 && raw[64+n];n++) {
        if(raw[64+n]=='/' || raw[64+n]=='\\') return fail(c,NXV_CORRUPT);
        entry->name[n]=(char)raw[64+n];
    }
    if(!n) return fail(c,NXV_CORRUPT);
    entry->directory=(entry->mode&0x30u)==0x20u;
    if((entry->mode&0x30u)!=0x10u && !entry->directory) return fail(c,NXV_CORRUPT);
    return NXV_OK;
}
static int claim(nxv_card *c,nxv_u32 *current,nxv_u32 *left,int owner) {
    nxv_u32 value, n=*current;
    if(!*left || n>=c->end || (c->owned[n/8]&(1u<<(n%8)))) return fail(c,NXV_CORRUPT);
    value=c->fat[n];
    if(!(value&0x80000000u)) return fail(c,NXV_CORRUPT);
    c->owned[n/8]|=(unsigned char)(1u<<(n%8));
    if(owner>=0) c->save[owner].value.allocated_clusters++;
    --*left;
    if(!*left) { if(value!=EOC) return fail(c,NXV_CORRUPT); }
    else {
        if(value==EOC || (value&FREE)>=c->end) return fail(c,NXV_CORRUPT);
        *current=value&FREE;
    }
    return NXV_OK;
}
static int push_dir(nxv_card *c,nxv_u32 first,nxv_u32 count,nxv_u32 parent,nxv_u32 index,int owner) {
    directory_frame *d;
    if(c->depth>=8 || count>512 || c->total_entries>4096-count) return fail(c,NXV_LIMIT);
    if(count<2 || first>=c->end) return fail(c,NXV_CORRUPT);
    c->total_entries+=count; d=&c->dirs[c->depth++]; memset(d,0,sizeof(*d));
    d->first=first; d->count=count; d->parent_first=parent; d->parent_index=index;
    d->chain_current=first; d->chain_left=(count+1)/2; d->save=owner;
    return NXV_OK;
}
static int header(nxv_card *c) {
    const unsigned char *data; nxv_u32 i,j,b1,b2; unsigned char raw[512];
    if(load(c,0,&data)!=NXV_OK) return c->status;
    if(memcmp(data,"Sony PS2 Memory Card Format ",28)) return fail(c,NXV_CORRUPT);
    if(memcmp(data+28,"1.2.0.0\0",8) || u16(data+40)!=512 || u16(data+42)!=2 ||
       u16(data+44)!=16 || u32(data+48)!=c->clusters || data[0x150]!=2) return fail(c,NXV_UNSUPPORTED);
    c->origin=u32(data+52); c->end=u32(data+56); c->root=u32(data+60);
    b1=u32(data+64); b2=u32(data+68); c->ifc=u32(data+80);
    c->window=c->clusters/1000*1000+1;
    if(!c->origin || c->origin>=c->clusters || !c->end || c->end>c->clusters-c->origin || c->root>=c->end ||
       b1>=c->clusters/8 || b2>=c->clusters/8 || b1==b2 || (b1<b2?b1:b2)*8<c->origin ||
       c->end!=(b1<b2?b1:b2)*8-c->origin || c->window>c->end ||
       !c->ifc || c->ifc>=c->origin) return fail(c,NXV_CORRUPT);
    for(i=1;i<32;i++) if(u32(data+80+i*4)!=EOC) return fail(c,NXV_UNSUPPORTED);
    for(i=0;i<32;i++) if(u32(data+208+i*4)!=EOC) return fail(c,NXV_UNSUPPORTED);
    if(load(c,c->ifc,&data)!=NXV_OK) return c->status;
    c->table_count=c->clusters/256;
    for(i=0;i<c->table_count;i++) {
        c->tables[i]=u32(data+i*4);
        if(!c->tables[i] || c->tables[i]>=c->origin || c->tables[i]==c->ifc) return fail(c,NXV_CORRUPT);
        for(j=0;j<i;j++) if(c->tables[i]==c->tables[j]) return fail(c,NXV_CORRUPT);
    }
    /* Root entry count is not trusted until its directory chain is validated. */
    if(load(c,c->origin+c->root,&data)!=NXV_OK) return c->status;
    memcpy(raw,data,512);
    c->root_count=u32(raw+4);
    if(push_dir(c,c->root,c->root_count,0,0,-1)!=NXV_OK) return c->status;
    c->phase=1; c->scan=0; return NXV_OK;
}
static int tree_unit(nxv_card *c) {
    directory_frame *d; unsigned char raw[512]; nxv_entry e;
    nxv_u32 i,hash,first,index,token; unsigned int matches=0;
    int owner;
    if(c->pending_file) {
        if(claim(c,&c->file_current,&c->file_left,c->pending_owner)!=NXV_OK) return c->status;
        if(!c->file_left) c->pending_file=0;
        return NXV_OK;
    }
    if(!c->depth) { c->phase=4; c->scan=0; return NXV_OK; }
    d=&c->dirs[c->depth-1];
    if(!d->validated) {
        if(claim(c,&d->chain_current,&d->chain_left,d->save)!=NXV_OK) return c->status;
        if(!d->chain_left) d->validated=1;
        return NXV_OK;
    }
    if(d->index==d->count) { --c->depth; return NXV_OK; }
    index=d->index;
    if(entry_at(c,d->first,index,raw,&token)!=NXV_OK) return c->status;
    if(!(u16(raw)&0x8000u)) {
        if(index<2) return fail(c,NXV_CORRUPT);
        ++d->index; return NXV_OK;
    }
    if(decode(c,raw,&e)!=NXV_OK) return c->status;
    first=u32(raw+16);
    if(index<2) {
        if(!e.directory || strcmp(e.name,index==0?".":"..")) return fail(c,NXV_CORRUPT);
        if(index==0 && (first!=d->parent_first || u32(raw+20)!=d->parent_index)) return fail(c,NXV_CORRUPT);
        ++d->index; return NXV_OK;
    }
    if(!strcmp(e.name,".") || !strcmp(e.name,"..")) return fail(c,NXV_CORRUPT);
    hash=2166136261u;
    for(i=0;e.name[i];i++) { hash^=(unsigned char)e.name[i]; hash*=16777619u; }
    for(i=0;i<d->seen;i++) if(d->hashes[i]==hash) {
        const unsigned char *old; nxv_u32 t=d->tokens[i];
        if(++matches>4) return fail(c,NXV_LIMIT);
        if(load(c,c->origin+t/2,&old)!=NXV_OK) return c->status;
        {
            unsigned int j; const unsigned char *name=old+(t%2)*512+64;
            for(j=0;j<32;j++) if(name[j]!=raw[64+j] || !name[j]) break;
            if(j==32 || (!name[j] && !raw[64+j])) return fail(c,NXV_CORRUPT);
        }
    }
    d->hashes[d->seen]=hash; d->tokens[d->seen++]=token; ++d->index; owner=d->save;
    if(e.directory) {
        if(c->depth==1) {
            if(c->saves==256) return fail(c,NXV_LIMIT);
            owner=(int)c->saves++;
            c->save[owner].value.entry=e; c->save[owner].value.reference.session=c->tag;
            c->save[owner].value.reference.index=(nxv_u32)owner;
            c->save[owner].first=first; c->save[owner].count=e.length;
            c->save[owner].root_index=index;
        }
        return push_dir(c,first,e.length,d->first,index,owner);
    }
    if(e.length>c->source.bytes) return fail(c,NXV_CORRUPT);
    if(owner>=0) {
        nxv_save *save=&c->save[owner].value;
        if(save->logical_bytes>c->source.bytes-e.length) return fail(c,NXV_CORRUPT);
        save->logical_bytes+=e.length; save->file_count++;
    }
    if(!e.length) { if(first!=EOC) return fail(c,NXV_CORRUPT); return NXV_OK; }
    c->file_current=first; c->file_left=(e.length+1023)/1024;
    c->pending_owner=owner; c->pending_file=1; return NXV_OK;
}

static int read_exact(nxv_card *c,nxv_u64 offset,void *data,nxv_u32 size)
{
    int result;
    if(guard(c)!=NXV_OK) return c->status;
    result=c->source.read(c->source.context,offset,data,size);
    if(guard(c)!=NXV_OK) return c->status;
    return result==(int)size?NXV_OK:fail(c,NXV_IO);
}

static unsigned char ps1_checksum(const unsigned char *data)
{
    unsigned int i;
    unsigned char checksum=0;
    for(i=0;i<PS1_FRAME-1;++i) checksum^=data[i];
    return checksum;
}

static int ps1_scan(nxv_card *c)
{
    unsigned char frames[16][PS1_FRAME];
    unsigned int i,j,used=0;
    if(read_exact(c,0,frames,sizeof(frames))!=NXV_OK) return c->status;
    if(memcmp(frames[0],"MC",2) || ps1_checksum(frames[0])!=frames[0][127]) return fail(c,NXV_CORRUPT);
    for(i=0;i<PS1_SLOTS;++i) {
        const unsigned char *row=frames[i+1];
        if(ps1_checksum(row)!=row[127]) return fail(c,NXV_CORRUPT);
        if(u32(row)>=0xa0 && u32(row)<=0xa3) { c->fat[i]=FREE; ++c->sdk_free; continue; }
        if(u32(row)<PS1_HEAD || u32(row)>PS1_LAST) return fail(c,NXV_CORRUPT);
        c->fat[i]=u16(row+8)==0xffffu?EOC:u16(row+8);
    }
    for(i=0;i<PS1_SLOTS;++i) if(frames[i+1][0]==PS1_HEAD) {
        const unsigned char *row=frames[i+1];
        nxv_u32 current=i, length=u32(row+4), count;
        save_record *record=&c->save[c->saves];
        if(!length || length>PS1_SLOTS*NXV_PS1_BLOCK_BYTES) return fail(c,NXV_CORRUPT);
        count=(length+NXV_PS1_BLOCK_BYTES-1)/NXV_PS1_BLOCK_BYTES;
        for(j=0;j<count;++j) {
            if(current>=PS1_SLOTS || (used&(1u<<current)) ||
               frames[current+1][0]!=(j==0?PS1_HEAD:j+1==count?PS1_LAST:PS1_MID) ||
               ((c->fat[current]==EOC)!=(j+1==count))) return fail(c,NXV_CORRUPT);
            used|=1u<<current;
            current=c->fat[current];
        }
        for(j=0;j<20 && row[10+j];++j) {
            if(row[10+j]=='/' || row[10+j]=='\\') return fail(c,NXV_CORRUPT);
            record->value.entry.name[j]=(char)row[10+j];
        }
        if(!j || !strcmp(record->value.entry.name,".") || !strcmp(record->value.entry.name,".."))
            return fail(c,NXV_CORRUPT);
        for(j=0;j<c->saves;++j)
            if(!strcmp(record->value.entry.name,c->save[j].value.entry.name)) return fail(c,NXV_CORRUPT);
        /* Normalize to a save row, with no date field in the PS1 format. */
        record->value.entry.mode=0x9027;
        record->value.entry.directory=1;
        record->value.entry.length=2;
        record->value.reference.session=c->tag;
        record->value.reference.index=c->saves++;
        record->first=i;
        record->count=record->value.allocated_clusters=count;
        record->value.logical_bytes=length;
        record->value.file_count=1;
    }
    for(i=0;i<PS1_SLOTS;++i)
        if((c->fat[i]!=FREE)!=((used&(1u<<i))!=0)) return fail(c,NXV_CORRUPT);
    c->structural_free=c->sdk_free;
    c->window=PS1_SLOTS;
    c->status=NXV_OK;
    return NXV_OK;
}

size_t nxv_workspace_bytes(void) { return sizeof(nxv_card); }
int nxv_begin(nxv_workspace *work,const nxv_source *source,nxv_u64 tag,nxv_card **out) {
    nxv_card *c;
    if(!out) return NXV_ARGUMENT;
    *out=0;
    if(!work || !source || !source->read || !source->unchanged || !tag) return NXV_ARGUMENT;
    c=(nxv_card *)work; memset(c,0,sizeof(*c)); c->source=*source; c->tag=tag; c->status=NXV_MORE;
    *out=c;
    if(source->bytes!=NXV_IMAGE_BYTES && source->bytes!=NXV_IMAGE64_BYTES && source->bytes!=NXV_PS1_IMAGE_BYTES)
        return fail(c,NXV_UNSUPPORTED);
    c->clusters=(nxv_u32)(source->bytes/1024);
    return guard(c)==NXV_OK?NXV_MORE:c->status;
}
int nxv_step(nxv_card *c,unsigned int units) {
    unsigned int n; const unsigned char *data; nxv_u32 v,i;
    if(!c || !units || units>8) return NXV_ARGUMENT;
    if(guard(c)!=NXV_OK) return c->status;
    if(c->status==NXV_OK) return NXV_OK;
    if(c->source.bytes==NXV_PS1_IMAGE_BYTES) return ps1_scan(c);
    for(n=0;n<units;n++) {
        if(guard(c)!=NXV_OK) return c->status;
        if(++c->operations>NXV_MAX_CLUSTERS*2) return fail(c,NXV_LIMIT);
        if(c->phase==0) { if(header(c)!=NXV_OK) return c->status; }
        else if(c->phase==1) {
            if(load(c,c->tables[c->scan],&data)!=NXV_OK) return c->status;
            for(i=0;i<256;i++) c->fat[c->scan*256+i]=u32(data+i*4);
            if(++c->scan==c->table_count) { c->phase=2; c->scan=0; }
        } else if(c->phase==2) {
            for(i=0;i<256 && c->scan<c->end;++i,++c->scan) {
                v=c->fat[c->scan];
                if(v==FREE) { c->structural_free++; if(c->scan<c->window) c->sdk_free++; }
                else if(v!=EOC && (!(v&0x80000000u) || (v&FREE)>=c->end)) return fail(c,NXV_CORRUPT);
            }
            if(c->scan==c->end) c->phase=3;
        } else if(c->phase==3) { if(tree_unit(c)!=NXV_OK) return c->status; }
        else if(c->phase==4) {
            for(i=0;i<256 && c->scan<c->end;++i,++c->scan)
                if(((c->fat[c->scan]&0x80000000u)!=0) != ((c->owned[c->scan/8]&(1u<<(c->scan%8)))!=0))
                    return fail(c,NXV_CORRUPT);
            if(c->scan==c->end) { c->status=NXV_OK; break; }
        } else return fail(c,NXV_CORRUPT);
    }
    if(guard(c)!=NXV_OK) return c->status;
    return c->status;
}
static int ready(nxv_card *c) {
    if(!c) return NXV_ARGUMENT;
    if(guard(c)!=NXV_OK) return c->status;
    return c->status==NXV_OK?NXV_OK:NXV_NOT_READY;
}
int nxv_get_info(nxv_card *c,nxv_info *out) {
    int r;
    if(!out) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out)); r=ready(c); if(r!=NXV_OK) return r;
    out->image_bytes=(nxv_u32)c->source.bytes;
    out->cluster_bytes=c->source.bytes==NXV_PS1_IMAGE_BYTES?NXV_PS1_BLOCK_BYTES:1024;
    out->structural_free_clusters=c->structural_free; out->sdk_model_free_clusters=c->sdk_free;
    out->allocation_window_clusters=c->window; out->save_count=c->saves; return NXV_OK;
}
int nxv_get_save(nxv_card *c,nxv_u32 index,nxv_save *out) {
    int r;
    if(!out) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out)); r=ready(c); if(r!=NXV_OK) return r;
    if(index>=c->saves) return NXV_END;
    *out=c->save[index].value; return NXV_OK;
}
int nxv_ps1_title(nxv_card *c,nxv_save_ref ref,unsigned char title[65]) {
    unsigned char raw[68];
    int status=ready(c);
    if(status!=NXV_OK) return status;
    if(!title || c->source.bytes!=NXV_PS1_IMAGE_BYTES) return NXV_ARGUMENT;
    if(ref.session!=c->tag || ref.index>=c->saves) return NXV_STALE;
    if(read_exact(c,(c->save[ref.index].first+1)*NXV_PS1_BLOCK_BYTES,raw,sizeof(raw))!=NXV_OK) return c->status;
    if(memcmp(raw,"SC",2)) return NXV_END;
    memcpy(title,raw+4,64);
    title[64]=0;
    return NXV_OK;
}
int nxv_next_file(nxv_card *c,nxv_save_ref ref,nxv_u32 *cursor,nxv_entry *out,nxv_file_ref *opened) {
    unsigned char raw[512]; unsigned int i; int r;
    if(!out || !cursor || !opened) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out)); memset(opened,0,sizeof(*opened));
    r=ready(c); if(r!=NXV_OK) return r;
    if(ref.session!=c->tag || ref.index>=c->saves) return NXV_STALE;
    if(c->source.bytes==NXV_PS1_IMAGE_BYTES) return NXV_END;
    if(*cursor>=c->save[ref.index].count) return NXV_END;
    if(entry_at(c,c->save[ref.index].first,*cursor,raw,0)!=NXV_OK) return c->status;
    if(*cursor<2 || !(u16(raw)&0x8000u)) { ++*cursor; return NXV_MORE; }
    if(decode(c,raw,out)!=NXV_OK) return c->status;
    if(out->directory) { ++*cursor; return NXV_OK; }
    for(i=0;i<4;i++) if(!c->handles[i].active) break;
    if(i==4 || c->serial==0xffffffffu) { memset(out,0,sizeof(*out)); return NXV_LIMIT; }
    c->handles[i].active=1; c->handles[i].serial=++c->serial;
    c->handles[i].first=u32(raw+16); c->handles[i].length=out->length;
    opened->session=c->tag; opened->serial=c->serial; opened->slot=i;
    ++*cursor; return NXV_OK;
}
static file_handle *handle(nxv_card *c,nxv_file_ref ref) {
    if(ref.session!=c->tag || ref.slot>=4 || !c->handles[ref.slot].active ||
       ref.serial!=c->handles[ref.slot].serial) return 0;
    return &c->handles[ref.slot];
}
int nxv_read_file(nxv_card *c,nxv_file_ref ref,nxv_u32 offset,void *buffer,nxv_u32 capacity,nxv_u32 *count) {
    file_handle *f; nxv_u32 n,skip,current,at,part,done=0; const unsigned char *data; int r;
    if(!count || (!buffer && capacity) || capacity>4096) return NXV_ARGUMENT;
    *count=0; r=ready(c); if(r!=NXV_OK) return r;
    f=handle(c,ref); if(!f) return NXV_STALE;
    if(offset>f->length) return NXV_ARGUMENT;
    n=f->length-offset; if(n>capacity) n=capacity;
    if(!n) return NXV_OK;
    current=f->first; skip=offset/1024; at=offset%1024;
    while(skip--) {
        if(guard(c)!=NXV_OK) return c->status;
        if(current>=c->end || c->fat[current]==EOC) return fail(c,NXV_CORRUPT);
        current=c->fat[current]&FREE;
    }
    while(done<n) {
        if(current>=c->end || load(c,c->origin+current,&data)!=NXV_OK) {
            memset(buffer,0,capacity); return c->status<0?c->status:fail(c,NXV_CORRUPT);
        }
        part=1024-at; if(part>n-done) part=n-done;
        memcpy((unsigned char *)buffer+done,data+at,part); done+=part; at=0;
        if(done<n) current=c->fat[current]&FREE;
    }
    if(guard(c)!=NXV_OK) { memset(buffer,0,capacity); return c->status; }
    *count=done; return NXV_OK;
}
int nxv_close_file(nxv_card *c,nxv_file_ref ref) {
    file_handle *f;
    if(!c) return NXV_ARGUMENT;
    f=handle(c,ref); if(!f) return NXV_STALE;
    f->active=0; return NXV_OK;
}
void nxv_cancel(nxv_card *c) { if(c) { c->local_cancel=1; fail(c,NXV_CANCELED); } }
void nxv_close(nxv_card *c) { if(c) { nxv_cancel(c); c->tag=0; memset(c->handles,0,sizeof(c->handles)); } }

struct draft {
    nxv_card *card;
    nxv_draft_write write;
    nxv_u32 next_free;
    unsigned char dirty[256];
};

static void put32(unsigned char *p, nxv_u32 value)
{
    p[0]=(unsigned char)value; p[1]=(unsigned char)(value>>8);
    p[2]=(unsigned char)(value>>16); p[3]=(unsigned char)(value>>24);
}

static void set_fat(struct draft *draft, nxv_u32 cluster, nxv_u32 value)
{
    draft->card->fat[cluster]=value;
    draft->dirty[cluster/256]=1;
}

static int write_draft(struct draft *draft, nxv_u32 cluster, nxv_u32 offset,
                       const void *data, nxv_u32 size)
{
    if(guard(draft->card)!=NXV_OK) return draft->card->status;
    return draft->write(draft->card->source.context,(nxv_u64)cluster*1024+offset,data,size)?NXV_IO:NXV_OK;
}

static int save_fat(struct draft *draft)
{
    unsigned char raw[1024];
    nxv_u32 i,j;
    for(i=0;i<draft->card->table_count;++i) if(draft->dirty[i]) {
        for(j=0;j<256;++j) put32(raw+j*4,draft->card->fat[i*256+j]);
        if(write_draft(draft,draft->card->tables[i],0,raw,sizeof(raw))!=NXV_OK) return NXV_IO;
    }
    return NXV_OK;
}

static nxv_u32 allocate(struct draft *draft)
{
    nxv_card *card=draft->card;
    while(draft->next_free<card->window) {
        nxv_u32 cluster=draft->next_free++;
        if(card->fat[cluster]==FREE) { set_fat(draft,cluster,EOC); return cluster; }
    }
    return EOC;
}

static int place_entry(struct draft *draft, nxv_u32 first, nxv_u32 row,
                       const unsigned char *raw)
{
    nxv_u32 i;
    for(i=0;i<row/2;++i) first=draft->card->fat[first]&FREE;
    return write_draft(draft,draft->card->origin+first,(row%2)*512,raw,512);
}

static int clone_chain(nxv_card *source, nxv_u32 first, struct draft *destination,
                       nxv_u32 *output)
{
    nxv_u32 previous=EOC;
    *output=EOC;
    while(first!=EOC) {
        const unsigned char *data;
        nxv_u32 cluster=allocate(destination);
        if(cluster==EOC) return NXV_LIMIT;
        if(load(source,source->origin+first,&data)!=NXV_OK) return source->status;
        if(write_draft(destination,destination->card->origin+cluster,0,data,1024)!=NXV_OK) return NXV_IO;
        if(previous==EOC) *output=cluster;
        else set_fat(destination,previous,0x80000000u|cluster);
        previous=cluster;
        first=source->fat[first]==EOC?EOC:source->fat[first]&FREE;
    }
    return NXV_OK;
}

static int clone_dir(nxv_card *source, nxv_u32 input, nxv_u32 count,
                     struct draft *destination, nxv_u32 parent, nxv_u32 row,
                     nxv_u32 grandparent, nxv_u32 parent_row, nxv_u32 *output)
{
    unsigned char raw[512];
    nxv_u32 i;
    int status=clone_chain(source,input,destination,output);
    if(status!=NXV_OK) return status;
    for(i=0;i<count;++i) {
        nxv_u32 first,new_first;
        if(entry_at(source,input,i,raw,0)!=NXV_OK) return source->status;
        if(!(u16(raw)&0x8000u)) continue;
        first=u32(raw+16);
        if(i<2) {
            put32(raw+16,i?grandparent:parent);
            put32(raw+20,i?parent_row:row);
        } else {
            if(u16(raw)&8u) return NXV_UNSUPPORTED;
            if((u16(raw)&0x30u)==0x20u)
                status=clone_dir(source,first,u32(raw+4),destination,*output,i,parent,row,&new_first);
            else status=clone_chain(source,first,destination,&new_first);
            if(status!=NXV_OK) return status;
            put32(raw+16,new_first);
        }
        if(place_entry(destination,*output,i,raw)!=NXV_OK) return NXV_IO;
    }
    return NXV_OK;
}

static int copy_save(nxv_card *source, const save_record *save, struct draft *destination)
{
    nxv_card *card=destination->card;
    unsigned char raw[512];
    nxv_u32 row,new_first;
    int status;
    if(save->value.entry.mode&8u) return NXV_UNSUPPORTED;
    if(card->saves>=NXV_MAX_SAVES || save->value.allocated_clusters>card->sdk_free) return NXV_LIMIT;
    for(row=2;row<card->root_count;++row) {
        nxv_entry entry;
        if(entry_at(card,card->root,row,raw,0)!=NXV_OK) return card->status;
        if(!(u16(raw)&0x8000u)) continue;
        if(decode(card,raw,&entry)!=NXV_OK) return card->status;
        if(!strcmp(entry.name,save->value.entry.name)) return NXV_STALE;
    }
    for(row=2;row<card->root_count;++row) {
        if(entry_at(card,card->root,row,raw,0)!=NXV_OK) return card->status;
        if(!(u16(raw)&0x8000u)) break;
    }
    if(row==card->root_count) {
        if(row>=512) return NXV_LIMIT;
        if(!(row%2)) {
            unsigned char empty[1024];
            nxv_u32 last=card->root, extra=allocate(destination);
            if(extra==EOC) return NXV_LIMIT;
            while(card->fat[last]!=EOC) last=card->fat[last]&FREE;
            memset(empty,0,sizeof(empty));
            if(write_draft(destination,card->origin+extra,0,empty,sizeof(empty))!=NXV_OK) return NXV_IO;
            set_fat(destination,last,0x80000000u|extra);
        }
        if(entry_at(card,card->root,0,raw,0)!=NXV_OK) return card->status;
        put32(raw+4,row+1);
        if(place_entry(destination,card->root,0,raw)!=NXV_OK) return NXV_IO;
    }
    status=clone_dir(source,save->first,save->count,destination,card->root,row,card->root,0,&new_first);
    if(status!=NXV_OK) return status;
    if(entry_at(source,source->root,save->root_index,raw,0)!=NXV_OK) return source->status;
    put32(raw+16,new_first);
    if(place_entry(destination,card->root,row,raw)!=NXV_OK) return NXV_IO;
    return save_fat(destination);
}

static void release_chain(struct draft *draft, nxv_u32 first)
{
    while(first!=EOC) {
        nxv_u32 next=draft->card->fat[first];
        set_fat(draft,first,FREE);
        first=next==EOC?EOC:next&FREE;
    }
}

static int release_dir(struct draft *draft, nxv_u32 first, nxv_u32 count)
{
    nxv_u32 i;
    unsigned char raw[512];
    for(i=2;i<count;++i) {
        nxv_u32 child;
        if(entry_at(draft->card,first,i,raw,0)!=NXV_OK) return draft->card->status;
        if(!(u16(raw)&0x8000u)) continue;
        child=u32(raw+16);
        if((u16(raw)&0x30u)==0x20u) {
            int status=release_dir(draft,child,u32(raw+4));
            if(status!=NXV_OK) return status;
        } else release_chain(draft,child);
    }
    release_chain(draft,first);
    return NXV_OK;
}

static int ps1_edit(nxv_card *source,const save_record *save,nxv_draft_write source_write,
                    nxv_card *destination,nxv_draft_write destination_write,
                    enum nxv_save_operation operation)
{
    unsigned char frame[PS1_FRAME], block[4096];
    nxv_u32 i, current=save->first;
    if(operation!=NXV_SAVE_DELETE) {
        nxv_u32 slots[PS1_SLOTS], found=0;
        if(destination->source.bytes!=NXV_PS1_IMAGE_BYTES) return NXV_UNSUPPORTED;
        if(save->count>destination->sdk_free) return NXV_LIMIT;
        for(i=0;i<destination->saves;++i)
            if(!strcmp(destination->save[i].value.entry.name,save->value.entry.name)) return NXV_STALE;
        for(i=0;i<PS1_SLOTS && found<save->count;++i)
            if(destination->fat[i]==FREE) slots[found++]=i;
        if(found!=save->count) return NXV_CORRUPT;
        for(i=0;i<save->count;++i) {
            nxv_u32 offset, next=i+1<save->count?slots[i+1]:0xffffu;
            for(offset=0;offset<NXV_PS1_BLOCK_BYTES;offset+=sizeof(block)) {
                if(read_exact(source,(current+1)*NXV_PS1_BLOCK_BYTES+offset,block,sizeof(block))!=NXV_OK) return source->status;
                if(destination_write(destination->source.context,(slots[i]+1)*NXV_PS1_BLOCK_BYTES+offset,block,sizeof(block))) return NXV_IO;
            }
            if(read_exact(source,(current+1)*PS1_FRAME,frame,sizeof(frame))!=NXV_OK) return source->status;
            frame[8]=(unsigned char)next;
            frame[9]=(unsigned char)(next>>8);
            frame[127]=ps1_checksum(frame);
            if(destination_write(destination->source.context,(slots[i]+1)*PS1_FRAME,frame,sizeof(frame))) return NXV_IO;
            current=source->fat[current];
        }
    }
    if(operation!=NXV_SAVE_COPY) {
        current=save->first;
        for(i=0;i<save->count;++i) {
            if(read_exact(source,(current+1)*PS1_FRAME,frame,sizeof(frame))!=NXV_OK) return source->status;
            frame[0]=(unsigned char)(0xa0|(frame[0]&15u));
            frame[127]=ps1_checksum(frame);
            if(source_write(source->source.context,(current+1)*PS1_FRAME,frame,sizeof(frame))) return NXV_IO;
            current=source->fat[current];
        }
    }
    return NXV_OK;
}

int nxv_edit_save(nxv_card *source, const char *name, nxv_draft_write source_write,
                  nxv_card *destination, nxv_draft_write destination_write,
                  enum nxv_save_operation operation)
{
    struct draft edit_source, edit_destination;
    const save_record *save=0;
    nxv_u32 i;
    int status;
    unsigned char raw[512];
    if(!name || !*name || operation<NXV_SAVE_COPY || operation>NXV_SAVE_DELETE ||
       (operation!=NXV_SAVE_COPY && !source_write)) return NXV_ARGUMENT;
    status=ready(source);
    if(status!=NXV_OK) return status;
    for(i=0;i<source->saves;++i) if(!strcmp(source->save[i].value.entry.name,name)) {
        save=&source->save[i]; break;
    }
    if(!save) return NXV_END;
    if(operation!=NXV_SAVE_DELETE) {
        if(!destination_write || source==destination) return NXV_ARGUMENT;
        status=ready(destination);
        if(status!=NXV_OK) return status;
        if((source->source.bytes==NXV_PS1_IMAGE_BYTES)!=(destination->source.bytes==NXV_PS1_IMAGE_BYTES))
            return NXV_UNSUPPORTED;
    }
    if(source->source.bytes==NXV_PS1_IMAGE_BYTES)
        return ps1_edit(source,save,source_write,destination,destination_write,operation);
    if(operation!=NXV_SAVE_DELETE) {
        memset(&edit_destination,0,sizeof(edit_destination));
        edit_destination.card=destination; edit_destination.write=destination_write;
        status=copy_save(source,save,&edit_destination);
        if(status!=NXV_OK || operation==NXV_SAVE_COPY) return status;
    }
    memset(&edit_source,0,sizeof(edit_source));
    edit_source.card=source; edit_source.write=source_write;
    if(entry_at(source,source->root,save->root_index,raw,0)!=NXV_OK) return source->status;
    status=release_dir(&edit_source,save->first,save->count);
    if(status!=NXV_OK) return status;
    raw[1]&=0x7fu;
    if(place_entry(&edit_source,source->root,save->root_index,raw)!=NXV_OK) return NXV_IO;
    return save_fat(&edit_source);
}
