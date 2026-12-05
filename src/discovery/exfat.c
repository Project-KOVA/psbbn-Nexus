/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Read-only bounded exFAT subset. Layout reference: Microsoft exFAT specification.
 * No on-disk structure is modified. Not a mountable filesystem driver.
 */
#include "nexus_exfat.h"
#include <string.h>

#define IO_LIMIT (256u*1024u*1024u)
#define CHAIN_LIMIT 1048576u
#define DIRECTORY_LIMIT 32768u
static uint16_t le16(const unsigned char *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t le32(const unsigned char *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const unsigned char *p){return le32(p)|(uint64_t)le32(p+4)<<32;}
static uint32_t rotate32(uint32_t value){return (value>>1)|(value<<31);}
static uint16_t rotate16(uint16_t value){return (uint16_t)((value>>1)|((unsigned)value<<15));}
static int raw(struct nx_exfat *v,uint64_t at,void *data,size_t size)
{
    if(at>v->length || size>v->length-at)return NX_EX_BAD;
    if(v->io_bytes>IO_LIMIT || size>IO_LIMIT-v->io_bytes)return NX_EX_LIMIT;
    if(v->input.read_at(v->input.context,v->offset+at,data,size))return NX_EX_IO;
    v->io_bytes+=size;return NX_EX_OK;
}
static int cluster_valid(const struct nx_exfat *v,uint32_t c){return c>=2 && c-2<v->clusters;}
static int next_cluster(struct nx_exfat *v,uint32_t cluster,uint32_t *next)
{
    uint64_t index=(uint64_t)cluster*4;uint32_t sector=(uint32_t)(index/v->sector);int result;
    if(!cluster_valid(v,cluster) || sector>=v->fat_sectors)return NX_EX_BAD;
    if(++v->chain_steps>CHAIN_LIMIT)return NX_EX_LIMIT;
    if(v->cached_fat_sector!=sector) {
        result=raw(v,((uint64_t)v->fat_sector+sector)*v->sector,v->fat_cache,v->sector);
        if(result)return result;
        v->cached_fat_sector=sector;
    }
    *next=le32(v->fat_cache+index%v->sector);
    if(*next>=0xfffffff8u)return NX_EX_END;
    if(!cluster_valid(v,*next) || *next==cluster)return NX_EX_BAD;
    return NX_EX_OK;
}
static int locate(struct nx_exfat *v,const struct nx_exfat_file *file,uint64_t index,uint32_t *out)
{
    uint32_t c=file->cluster,slow=c,fast=c;uint64_t i;int result,cycle_active=1;
    if(!cluster_valid(v,c))return NX_EX_BAD;
    if(file->contiguous) {
        if(index>=v->clusters || (uint64_t)c+index>v->clusters+1u)return NX_EX_BAD;
        *out=(uint32_t)(c+index);return NX_EX_OK;
    }
    if(index>CHAIN_LIMIT)return NX_EX_LIMIT;
    for(i=0;i<index;i++) {
        result=next_cluster(v,c,&c);if(result)return result;
        if(cycle_active) {
            result=next_cluster(v,slow,&slow);if(result && result!=NX_EX_END)return result;
            if(result==NX_EX_END){cycle_active=0;continue;}
            result=next_cluster(v,fast,&fast);if(result && result!=NX_EX_END)return result;
            if(!result)result=next_cluster(v,fast,&fast);
            if(result && result!=NX_EX_END)return result;
            if(result==NX_EX_END)cycle_active=0;
            else if(fast==slow)return NX_EX_BAD;
        }
    }
    *out=c;return NX_EX_OK;
}
static int stream_read(struct nx_exfat *v,const struct nx_exfat_file *f,uint64_t at,void *data,size_t size,int allocation);
static int allocated(struct nx_exfat *v,uint32_t cluster)
{
    unsigned char bits;int result;
    if(!v->bitmap_ready)return NX_EX_OK;
    result=stream_read(v,&v->bitmap,(cluster-2u)/8u,&bits,1,0);
    if(result)return result;
    return bits&(1u<<((cluster-2u)%8u))?NX_EX_OK:NX_EX_BAD;
}
static int stream_read(struct nx_exfat *v,const struct nx_exfat_file *f,uint64_t at,void *data,size_t size,int allocation)
{
    unsigned char *target=data;size_t done=0;int result;
    if(at>f->length || size>f->length-at)return NX_EX_BAD;
    while(done<size) {
        uint64_t position=at+done,inside=position%v->cluster_bytes,physical;
        size_t chunk=size-done;uint32_t cluster;
        if(position>=f->valid_length){memset(target+done,0,size-done);break;}
        if(chunk>v->cluster_bytes-inside)chunk=(size_t)(v->cluster_bytes-inside);
        if(chunk>f->valid_length-position)chunk=(size_t)(f->valid_length-position);
        result=locate(v,f,position/v->cluster_bytes,&cluster);if(result)return result;
        if(allocation){result=allocated(v,cluster);if(result)return result;}
        physical=(uint64_t)v->heap_sector*v->sector+(uint64_t)(cluster-2u)*v->cluster_bytes+inside;
        result=raw(v,physical,target+done,chunk);if(result)return result;
        done+=chunk;
    }
    return NX_EX_OK;
}
int nx_exfat_read(struct nx_exfat *v,const struct nx_exfat_file *f,uint64_t at,void *data,size_t size)
{return stream_read(v,f,at,data,size,1);}
void nx_exfat_cursor_init(struct nx_exfat_cursor *c,const struct nx_exfat_file *f)
{
    struct nx_exfat_file file=*f;
    memset(c,0,sizeof(*c));c->file=file;c->cluster=c->slow=c->fast=file.cluster;c->cycle_active=1;
}
int nx_exfat_cursor_read(struct nx_exfat *v,struct nx_exfat_cursor *c,uint64_t at,void *data,size_t size)
{
    unsigned char *out=data;size_t done=0;int r;
    if(size>65536 || at>c->file.length || size>c->file.length-at)return NX_EX_BAD;
    v->io_bytes=0;v->chain_steps=0;
    while(done<size){
        uint64_t pos=at+done,index=pos/v->cluster_bytes,inside=pos%v->cluster_bytes,physical;
        size_t n=size-done;uint32_t cluster;
        if(pos>=c->file.valid_length){memset(out+done,0,size-done);break;}
        if(n>v->cluster_bytes-inside)n=(size_t)(v->cluster_bytes-inside);
        if(n>c->file.valid_length-pos)n=(size_t)(c->file.valid_length-pos);
        if(c->file.contiguous){
            r=locate(v,&c->file,index,&cluster);if(r)return r;
        }else{
            if(index<c->index)nx_exfat_cursor_init(c,&c->file);
            while(c->index<index){
                r=next_cluster(v,c->cluster,&c->cluster);if(r)return r;
                ++c->index;
                if(c->cycle_active){
                    r=next_cluster(v,c->slow,&c->slow);if(r&&r!=NX_EX_END)return r;
                    if(r==NX_EX_END){c->cycle_active=0;continue;}
                    r=next_cluster(v,c->fast,&c->fast);if(r&&r!=NX_EX_END)return r;
                    if(!r)r=next_cluster(v,c->fast,&c->fast);
                    if(r&&r!=NX_EX_END)return r;
                    if(r==NX_EX_END)c->cycle_active=0;
                    else if(c->slow==c->fast)return NX_EX_BAD;
                }
            }
            cluster=c->cluster;
        }
        r=allocated(v,cluster);if(r)return r;
        physical=(uint64_t)v->heap_sector*v->sector+(uint64_t)(cluster-2u)*v->cluster_bytes+inside;
        r=raw(v,physical,out+done,n);if(r)return r;
        done+=n;
    }
    return NX_EX_OK;
}
static int boot_region(struct nx_exfat *v,unsigned first)
{
    unsigned char sector[4096];uint32_t sum=0;unsigned s,i;int result;
    for(s=0;s<11;s++) {
        result=raw(v,(uint64_t)(first+s)*v->sector,sector,v->sector);if(result)return result;
        for(i=0;i<v->sector;i++) {
            if(!s && (i==106 || i==107 || i==112))continue;
            sum=rotate32(sum)+sector[i];
        }
    }
    result=raw(v,(uint64_t)(first+11)*v->sector,sector,v->sector);if(result)return result;
    for(i=0;i<v->sector;i+=4)if(le32(sector+i)!=sum)return NX_EX_BAD;
    return NX_EX_OK;
}
static struct nx_exfat_file root_file(const struct nx_exfat *v)
{
    struct nx_exfat_file f;
    memset(&f,0,sizeof(f));f.cluster=v->root_cluster;f.root=1;f.directory=1;
    f.length=(uint64_t)DIRECTORY_LIMIT*32;f.valid_length=f.length;return f;
}
static int directory_entry(struct nx_exfat *v,const struct nx_exfat_file *f,uint64_t at,unsigned char *entry)
{
    int result;
    if(at==f->length)return NX_EX_END;
    result=stream_read(v,f,at,entry,32,v->bitmap_ready!=0);
    if(result==NX_EX_END&&!f->root)return NX_EX_BAD;
    return result;
}
static int system_files(struct nx_exfat *v)
{
    struct nx_exfat_file root=root_file(v),upcase;
    unsigned char entry[32],buffer[4096];uint64_t at;unsigned bitmap_count=0,upcase_count=0;
    uint32_t checksum=0,expected=0;int result;memset(&upcase,0,sizeof(upcase));
    for(at=0;at<root.length;at+=32) {
        result=directory_entry(v,&root,at,entry);
        if(result==NX_EX_END)break;
        if(result)return result;
        if(!entry[0])break;
        if(entry[0]==0x81) {
            if(bitmap_count++ || entry[1])return NX_EX_UNSUPPORTED;
            v->bitmap.cluster=le32(entry+20);v->bitmap.length=le64(entry+24);
            v->bitmap.valid_length=v->bitmap.length;
        }else if(entry[0]==0x82) {
            if(upcase_count++)return NX_EX_BAD;
            expected=le32(entry+4);upcase.cluster=le32(entry+20);upcase.length=le64(entry+24);upcase.valid_length=upcase.length;
        }
    }
    if(at==root.length)return NX_EX_LIMIT;
    if(bitmap_count!=1 || upcase_count!=1 || !cluster_valid(v,v->bitmap.cluster) ||
       v->bitmap.length<((uint64_t)v->clusters+7)/8 || v->bitmap.length>(uint64_t)v->clusters*v->cluster_bytes ||
       !cluster_valid(v,upcase.cluster)||!upcase.length||upcase.length>262144)return NX_EX_BAD;
    v->bitmap_ready=1;
    result=allocated(v,v->bitmap.cluster);if(result)return result;
    result=allocated(v,v->root_cluster);if(result)return result;
    {
        uint32_t cluster=v->root_cluster;unsigned links;
        unsigned maximum=(DIRECTORY_LIMIT*32u+v->cluster_bytes-1u)/v->cluster_bytes;
        for(links=0;links<maximum;links++) {
            result=allocated(v,cluster);if(result)return result;
            result=next_cluster(v,cluster,&cluster);
            if(result==NX_EX_END)break;
            if(result)return result;
        }
        if(links==maximum)return NX_EX_LIMIT;
    }
    for(at=0;at<upcase.length;at+=sizeof(buffer)) {
        size_t chunk=(size_t)(upcase.length-at);size_t i;
        if(chunk>sizeof(buffer))chunk=sizeof(buffer);
        result=stream_read(v,&upcase,at,buffer,chunk,1);if(result)return result;
        for(i=0;i<chunk;i++)checksum=rotate32(checksum)+buffer[i];
    }
    return checksum==expected?NX_EX_OK:NX_EX_BAD;
}
int nx_exfat_open(struct nx_exfat *v,const struct nx_reader *input,uint64_t offset,uint64_t length)
{
    unsigned char boot[512],backup[512];uint64_t sectors,heap_end;unsigned i;int result;
    memset(v,0,sizeof(*v));
    if(!input||!input->read_at||offset>input->size||length>input->size-offset||length<24u*512)return NX_EX_BAD;
    v->input=*input;v->offset=offset;v->length=length;v->cached_fat_sector=UINT32_MAX;
    result=raw(v,0,boot,sizeof(boot));if(result)return result;
    if(memcmp(boot+3,"EXFAT   ",8)||le16(boot+510)!=0xaa55)return NX_EX_BAD;
    for(i=11;i<64;i++)if(boot[i])return NX_EX_BAD;
    if(boot[108]<9||boot[108]>12||boot[109]>25-boot[108]||boot[110]!=1||le16(boot+104)!=0x100)
        return NX_EX_UNSUPPORTED;
    if(le16(boot+106)&0x000fu)return NX_EX_UNSUPPORTED;
    v->sector=1u<<boot[108];v->cluster_bytes=1u<<(boot[108]+boot[109]);
    sectors=le64(boot+72);
    if(sectors>length/v->sector || sectors<24)return NX_EX_BAD;
    v->length=sectors*v->sector;v->fat_sector=le32(boot+80);v->fat_sectors=le32(boot+84);
    v->heap_sector=le32(boot+88);v->clusters=le32(boot+92);v->root_cluster=le32(boot+96);v->serial=le32(boot+100);
    heap_end=(uint64_t)v->heap_sector*v->sector+(uint64_t)v->clusters*v->cluster_bytes;
    if(!v->clusters||v->clusters>0xfffffff5u||!cluster_valid(v,v->root_cluster)||v->fat_sector<24||
       !v->fat_sectors||(uint64_t)v->fat_sectors*v->sector<((uint64_t)v->clusters+2)*4||
       (uint64_t)v->fat_sector+v->fat_sectors>v->heap_sector||heap_end>v->length)return NX_EX_BAD;
    result=boot_region(v,0);if(result)return result;
    result=boot_region(v,12);if(result)return result;
    result=raw(v,(uint64_t)12*v->sector,backup,sizeof(backup));if(result)return result;
    if(memcmp(boot+64,backup+64,42)||memcmp(boot+108,backup+108,3)||memcmp(backup+3,"EXFAT   ",8))return NX_EX_BAD;
    return system_files(v);
}
static int utf16_name(const unsigned char *entries,unsigned length,char *out,size_t capacity)
{
    unsigned i;size_t used=0;
    for(i=0;i<length;i++) {
        uint32_t value=le16(entries+(i/15)*32+2+(i%15)*2);unsigned bytes,j;uint32_t code;
        if(value>=0xd800&&value<=0xdbff) {
            uint32_t second;
            if(++i==length)return NX_EX_BAD;
            second=le16(entries+(i/15)*32+2+(i%15)*2);
            if(second<0xdc00||second>0xdfff)return NX_EX_BAD;
            value=0x10000+((value-0xd800)<<10)+(second-0xdc00);
        }else if(value>=0xdc00&&value<=0xdfff)return NX_EX_BAD;
        if(!value||value<32||value==127||value=='/'||value=='\\'||value==':'||value=='"'||value=='*'||value=='?'||value=='<'||value=='>'||value=='|')return NX_EX_BAD;
        bytes=value<0x80?1u:value<0x800?2u:value<0x10000?3u:4u;
        if(bytes>=capacity-used)return NX_EX_LIMIT;
        if(bytes==1){out[used++]=(char)value;continue;}
        code=value;
        for(j=bytes-1;j>0;j--){out[used+j]=(char)(0x80|(code&63));code>>=6;}
        out[used]=(char)((bytes==2?0xc0:bytes==3?0xe0:0xf0)|code);used+=bytes;
    }
    out[used]=0;
    return nx_utf8(out,capacity)?NX_EX_OK:NX_EX_BAD;
}
static int begins_folder(const char *a,const char *b)
{
    while(*a&&*b) {
        unsigned x=(unsigned char)*a++,y=(unsigned char)*b++;
        if(x>='a'&&x<='z')x-=32;
        if(y>='a'&&y<='z')y-=32;
        if(x!=y)return 0;
    }
    return !*b&&(!*a||*a=='/');
}
static int walk_directory(struct nx_exfat *v,const struct nx_exfat_file *dir,const char *prefix,
                          uint32_t *ancestors,unsigned depth,unsigned *budget,nx_exfat_visitor visitor,void *context,
                          const char *folder)
{
    unsigned char set[19*32];uint64_t at=0;int result;unsigned ancestor;
    if(depth>8)return NX_EX_LIMIT;
    for(ancestor=0;ancestor<depth;ancestor++)if(ancestors[ancestor]==dir->cluster)return NX_EX_BAD;
    ancestors[depth]=dir->cluster;
    for(;;at+=32) {
        unsigned secondary,i,name_entries,length;uint16_t sum=0;
        struct nx_exfat_file file;char name[1024],relative[NX_PATH_BYTES];
        if(!(*budget)--)return NX_EX_LIMIT;
        result=directory_entry(v,dir,at,set);
        if(result==NX_EX_END)return NX_EX_OK;
        if(result)return result;
        if(!set[0])return NX_EX_OK;
        if(!(set[0]&0x80))continue;
        if(set[0]!=0x85) {
            if((dir->root&&(set[0]==0x81||set[0]==0x82||set[0]==0x83))||(set[0]&0x20))continue;
            return NX_EX_UNSUPPORTED;
        }
        secondary=set[1];if(secondary<2||secondary>18)return NX_EX_UNSUPPORTED;
        for(i=1;i<=secondary;i++) {
            result=directory_entry(v,dir,at+(uint64_t)i*32,set+i*32);
            if(result)return result==NX_EX_END?NX_EX_BAD:result;
        }
        for(i=0;i<(secondary+1)*32;i++)if(i!=2&&i!=3)sum=(uint16_t)(rotate16(sum)+set[i]);
        if(sum!=le16(set+2)||set[32]!=0xc0||(set[33]!=1&&set[33]!=3))return NX_EX_BAD;
        length=set[35];name_entries=(length+14)/15;
        if(!length||secondary!=1+name_entries)return NX_EX_UNSUPPORTED;
        for(i=0;i<name_entries;i++)if(set[64+i*32]!=0xc1||set[65+i*32])return NX_EX_BAD;
        result=utf16_name(set+64,length,name,sizeof(name));if(result)return result;
        {
            size_t a=strlen(prefix),b=strlen(name),slash=a?1u:0u;
            if(a+slash+b>=sizeof(relative))return NX_EX_LIMIT;
            memcpy(relative,prefix,a);if(slash)relative[a]='/';
            memcpy(relative+a+slash,name,b+1);
        }
        if(!nx_relative_path(relative))return NX_EX_LIMIT;
        memset(&file,0,sizeof(file));file.cluster=le32(set+52);file.length=le64(set+56);file.valid_length=le64(set+40);
        file.contiguous=(set[33]&2)!=0;file.directory=(le16(set+4)&16)!=0;
        file.modified_token=((uint64_t)le32(set+12)<<16)|((uint64_t)set[21]<<8)|set[23];
        file.created_datetime=le32(set+8);
        file.created_10ms=set[20];
        if(file.length>(uint64_t)v->clusters*v->cluster_bytes||file.valid_length>file.length||
           (file.length&&!cluster_valid(v,file.cluster))||(!file.length&&(file.cluster||file.contiguous))||
           (file.contiguous&&((file.length+v->cluster_bytes-1)/v->cluster_bytes>v->clusters-(file.cluster-2u))))return NX_EX_BAD;
        at+=(uint64_t)secondary*32;
        if(file.directory) {
            if(folder&&!begins_folder(relative,folder)&&!begins_folder(folder,relative))continue;
            if(!file.length||file.valid_length!=file.length||file.length%v->cluster_bytes||file.length>(uint64_t)DIRECTORY_LIMIT*32)return NX_EX_UNSUPPORTED;
            result=walk_directory(v,&file,relative,ancestors,depth+1,budget,visitor,context,folder);
        }else if(!folder||begins_folder(relative,folder))result=visitor(context,relative,&file);
        else result=NX_EX_OK;
        if(result)return result;
    }
}
int nx_exfat_walk(struct nx_exfat *v,nx_exfat_visitor visitor,void *context)
{
    uint32_t ancestors[9];unsigned budget=DIRECTORY_LIMIT;struct nx_exfat_file root=root_file(v);
    if(!v->bitmap_ready||!visitor)return NX_EX_BAD;
    return walk_directory(v,&root,"",ancestors,0,&budget,visitor,context,0);
}
int nx_exfat_walk_under(struct nx_exfat *v,const char *folder,nx_exfat_visitor visitor,void *context)
{
    uint32_t ancestors[9];unsigned budget=DIRECTORY_LIMIT;struct nx_exfat_file root=root_file(v);
    if(!v->bitmap_ready||!visitor||!folder||!nx_relative_path(folder))return NX_EX_BAD;
    return walk_directory(v,&root,"",ancestors,0,&budget,visitor,context,folder);
}
