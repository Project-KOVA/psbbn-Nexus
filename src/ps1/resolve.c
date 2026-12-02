/* SPDX-License-Identifier: MIT. HDD/exFAT access is read-only throughout. */
#include "nexus_ps1_library.h"
#include "psxcore_hash.h"
#include <string.h>
#include <strings.h>

struct lookup { const char *path;unsigned count;struct nx_exfat_file file; };
static int found(void *context,const char *path,const struct nx_exfat_file *file)
{
    struct lookup *l=context;
    if(!strcasecmp(path,l->path)){l->count++;l->file=*file;}
    return l->count>1?NX_EX_BAD:NX_EX_OK;
}
int nx_ps1_file_find(struct nx_exfat *v,const char *path,struct nx_exfat_file *out)
{
    struct lookup l;int result;
    if(!v||!out||!path||!nx_relative_path(path))return -1;
    memset(&l,0,sizeof(l));l.path=path;
    result=nx_exfat_walk_under(v,path,found,&l);
    if(result||l.count!=1||l.file.directory||l.file.valid_length!=l.file.length)return -1;
    *out=l.file;return 0;
}
static int same(const struct nx_exfat_file *a,const struct nx_exfat_file *b)
{ return a->cluster==b->cluster&&a->length==b->length&&a->valid_length==b->valid_length&&a->contiguous==b->contiguous&&a->modified_token==b->modified_token; }
struct file_reader { struct nx_exfat *v;const struct nx_exfat_file *f; };
static int read_file(void *context,uint64_t at,void *data,size_t size)
{
    struct file_reader *r=context;
    return nx_exfat_read(r->v,r->f,at,data,size)!=NX_EX_OK;
}
static int digest_file(struct nx_exfat *v,const char *path,uint64_t length,unsigned char digest[32])
{
    struct nx_exfat_file before,after;unsigned char buffer[4096];uint64_t at=0;NpSha256 hash;
    if(nx_ps1_file_find(v,path,&before)||before.length!=length)return -1;
    np_sha256_init(&hash);
    while(at<length) {
        size_t n=length-at>sizeof(buffer)?sizeof(buffer):(size_t)(length-at);
        if(nx_exfat_read(v,&before,at,buffer,n))return -1;
        np_sha256_update(&hash,buffer,n);at+=n;
    }
    v->cached_fat_sector=UINT32_MAX;
    if(nx_ps1_file_find(v,path,&after)||!same(&before,&after))return -1;
    np_sha256_final(&hash,digest);return 0;
}
int nx_ps1_marker(struct nx_exfat *v,unsigned char out[16])
{
    struct nx_exfat_file file;unsigned char raw[64],hash[32],zero[16]={0};unsigned i;NpSha256 state;
    if(!out)return -1;
    memset(out,0,16);
    if(nx_ps1_file_find(v,"POPS/PSXCORE.VOLUME",&file)||file.length!=64||nx_exfat_read(v,&file,0,raw,64))return -1;
    if(memcmp(raw,"NPXV\1\0\0\0",8)||!memcmp(raw+8,zero,16))return -1;
    for(i=56;i<64;i++)if(raw[i])return -1;
    np_sha256_init(&state);np_sha256_update(&state,raw,24);np_sha256_final(&state,hash);
    if(memcmp(hash,raw+24,32))return -1;
    memcpy(out,raw+8,16);return 0;
}
int nx_ps1_firmware(struct nx_exfat *v)
{
    static const char *paths[]={"POPS/POPS.ELF","POPS/IOPRP252.IMG"};
    static const uint32_t sizes[]={3166988u,265233u};
    static const char *expected[]={"59df3389c4df88a572daa720b05507c52c34eddfa0031a6fbeec55e0c2d0fcb1",
        "3338b238d84d7d586b716677e3a1c03b2088b882ecfa17f91fc33798931ca3ba"};
    static const char hex[]="0123456789abcdef";unsigned i,j;unsigned char hash[32];
    for(i=0;i<2;i++) {
        if(digest_file(v,paths[i],sizes[i],hash))return -1;
        for(j=0;j<32;j++)if(expected[i][2*j]!=hex[hash[j]>>4]||expected[i][2*j+1]!=hex[hash[j]&15])return -1;
    }
    return 0;
}
static int card_image(struct nx_exfat *v,const char *path)
{
    struct nx_exfat_file file;
    unsigned char raw[128],sum=0;
    unsigned i;
    if(nx_ps1_file_find(v,path+1,&file)||file.length!=131072u||nx_exfat_read(v,&file,0,raw,128))return -1;
    if(raw[0]!='M'||raw[1]!='C')return -1;
    for(i=0;i<127;i++)sum^=raw[i];
    return sum==raw[127]?0:-1;
}
int nx_ps1_shared_cards(struct nx_exfat *v)
{
    return card_image(v,NX_PS1_SHARED_DIR "/card0.vmc") ||
           card_image(v,NX_PS1_SHARED_DIR "/card1.vmc") ? -1 : 0;
}
int nx_ps1_cards(struct nx_exfat *v,const struct nx_ps1_request *r)
{
    struct nx_ps1_arguments args;
    if(!nx_ps1_arguments_build(r,&args))return -1;
    return card_image(v,args.cards[0])||card_image(v,args.cards[1])?-1:0;
}
int nx_ps1_dependencies(struct nx_exfat *v,const struct nx_ps1_request *r)
{ return nx_ps1_firmware(v)||nx_ps1_cards(v,r)?-1:0; }
/* PsxCore v1 wire offsets. Read the bounded record without importing native
 * structure packing into the original PS2 Linux compiler. */
static uint64_t disc_le(const unsigned char *p,unsigned n)
{
    uint64_t value=0;
    while(n)value=(value<<8)|p[--n];
    return value;
}
static void disc_digest(const void *p,size_t n,unsigned char out[32])
{
    NpSha256 sha;
    np_sha256_init(&sha);np_sha256_update(&sha,p,n);np_sha256_final(&sha,out);
}
int nx_ps1_resolve_set(struct nx_exfat *v,const struct nx_ps1_request *r)
{
    unsigned char raw[1408],header[2048],hash[32],binding[536];
    struct nx_exfat_file f;
    struct nx_ps1_arguments args;
    unsigned i,j,count,initial;
    if(!nx_ps1_arguments_build(r,&args)||!args.descriptor[0]||
       nx_ps1_file_find(v,args.descriptor+1,&f)||f.length!=sizeof(raw)||
       nx_exfat_read(v,&f,0,raw,sizeof(raw)))return -1;
    disc_digest(raw,sizeof(raw),hash);
    if(memcmp(hash,r->set_sha256,32)||memcmp(raw,"NPDS\1\0\200\5",8)||
       memcmp(raw+16,r->volume_id,16))return -1;
    count=(unsigned)disc_le(raw+8,4);initial=(unsigned)disc_le(raw+12,4);
    if(count<2||count>4||initial>=count)return -1;
    memset(binding,0,sizeof(binding));
    strcpy((char *)binding,args.cards[0]);strcpy((char *)binding+256,args.cards[1]);
    binding[512]=1; /* ATA device zero, save volume follows both u32 fields. */
    memcpy(binding+520,r->volume_id,16);disc_digest(binding,sizeof(binding),hash);
    if(memcmp(hash,raw+32,32))return -1;
    for(i=0;i<count;++i) {
        const unsigned char *entry=raw+64+336*i;
        const char *path=(const char *)entry;
        if(!memchr(path,0,256)||strncmp(path,"/POPS/",6)||
           (i==initial && strcmp(path+1,r->path)))return -1;
        for(j=0;j<i;++j)if(!strcasecmp(path,(const char *)(raw+64+336*j)))return -1;
        if(nx_ps1_file_find(v,path+1,&f)||f.length!=disc_le(entry+256,8)||
           nx_exfat_read(v,&f,0,header,sizeof(header)))return -1;
        disc_digest(header,sizeof(header),hash);if(memcmp(hash,entry+264,32))return -1;
        disc_digest(header,1024,hash);if(memcmp(hash,entry+296,32))return -1;
    }
    return 0;
}
int nx_ps1_resolve(struct nx_exfat *v,const struct nx_ps1_request *r)
{
    struct nx_exfat_file before,after;struct nx_ps1_info info;struct nx_reader input;
    struct file_reader owner;
    unsigned char marker[16];
    if(!v||!nx_ps1_request_valid(r)||v->offset!=r->volume_offset||v->length!=r->volume_bytes||
       v->serial!=r->volume_serial||nx_ps1_marker(v,marker)||memcmp(marker,r->volume_id,16))return -1;
    if(nx_ps1_file_find(v,r->path,&before)||before.length!=r->image_bytes||before.modified_token!=r->modified_token)return -1;
    owner.v=v;owner.f=&before;input.context=&owner;input.size=before.length;input.read_at=read_file;
    if(nx_ps1_probe(&input,&info)||memcmp(info.header,r->header_sha1,20))return -1;
    v->cached_fat_sector=UINT32_MAX;
    if(nx_ps1_file_find(v,r->path,&after)||!same(&before,&after))return -1;
    return 0;
}
