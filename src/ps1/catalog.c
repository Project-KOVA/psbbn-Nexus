/* SPDX-License-Identifier: MIT. Explicit little-endian, pointer-free storage. */
#include "nexus_ps1_library.h"
#include "psxcore_hash.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define HEADER 104u
#define RECORD 56u
static uint64_t get(const unsigned char *p,unsigned n)
{ uint64_t v=0;while(n)v=(v<<8)|p[--n];return v; }
static void put(unsigned char *p,uint64_t v,unsigned n)
{ while(n--){*p++=(unsigned char)v;v>>=8;} }
static int serial_valid(const char *s)
{
    unsigned i;if(!s[0])return 1;
    if(s[11])return 0;
    for(i=0;i<11;i++)if(i<4?(s[i]<'A'||s[i]>'Z'):i==4?s[i]!='_':i==8?s[i]!='.':(s[i]<'0'||s[i]>'9'))return 0;
    return 1;
}
int nx_ps1_catalog_valid(const struct nx_ps1_catalog *c)
{
    unsigned i,j;
    if(!c||!c->next_id||c->count>NX_PS1_RECORDS||(c->count&&!c->records)||
       !c->offset||(c->offset&511)||!c->volume_bytes||(c->volume_bytes&511)||
       c->offset>UINT64_MAX-c->volume_bytes)return 0;
    for(i=0;i<c->count;i++) {
        const struct nx_ps1_record *r=c->records+i;size_t n;
        if(!r->id||r->id>=c->next_id||!nx_relative_path(r->path)||strncasecmp(r->path,"POPS/",5)||
           !nx_utf8(r->title,sizeof(r->title))||!r->title[0]||!serial_valid(r->serial)||
           r->state>NX_UNREADABLE||r->modified>UINT64_C(0xffffffffffff))return 0;
        n=strlen(r->path);if(n<10||strcasecmp(r->path+n-4,".VCD"))return 0;
        for(j=0;j<i;j++)if(c->records[j].id==r->id||!strcasecmp(c->records[j].path,r->path))return 0;
    }
    return 1;
}
static void checksum(const unsigned char *data,size_t size,unsigned char out[32])
{
    NpSha256 hash;unsigned char zero[32]={0};
    np_sha256_init(&hash);np_sha256_update(&hash,data,72);np_sha256_update(&hash,zero,32);
    np_sha256_update(&hash,data+HEADER,size-HEADER);np_sha256_final(&hash,out);
}
void nx_ps1_catalog_free(struct nx_ps1_catalog *c)
{ if(c){free(c->records);memset(c,0,sizeof(*c));} }
int nx_ps1_catalog_encode(const struct nx_ps1_catalog *c,unsigned char **out,size_t *bytes)
{
    size_t size=HEADER,at=HEADER;unsigned i;unsigned char *data;
    if(!out||!bytes)return -1;
    *out=NULL;*bytes=0;if(!nx_ps1_catalog_valid(c))return -1;
    for(i=0;i<c->count;i++)size+=RECORD+strlen(c->records[i].path)+strlen(c->records[i].title)+strlen(c->records[i].serial);
    if(size>NX_PS1_CATALOG_MAX)return -1;
    data=calloc(1,size);if(!data)return -1;
    memcpy(data,"NXPS1C01",8);put(data+8,HEADER,4);put(data+12,c->count,4);
    put(data+16,c->generation,8);put(data+24,c->next_id,8);put(data+32,c->offset,8);
    put(data+40,c->volume_bytes,8);put(data+48,c->serial,4);memcpy(data+52,c->marker,16);put(data+68,size-HEADER,4);
    for(i=0;i<c->count;i++) {
        const struct nx_ps1_record *r=c->records+i;
        size_t p=strlen(r->path),t=strlen(r->title),s=strlen(r->serial);
        put(data+at,r->id,8);put(data+at+8,r->size,8);put(data+at+16,r->state,4);put(data+at+20,r->modified,8);
        put(data+at+28,p,2);put(data+at+30,t,2);data[at+32]=(unsigned char)s;memcpy(data+at+36,r->header,20);at+=RECORD;
        memcpy(data+at,r->path,p);at+=p;memcpy(data+at,r->title,t);at+=t;memcpy(data+at,r->serial,s);at+=s;
    }
    checksum(data,size,data+72);*out=data;*bytes=size;return 0;
}
int nx_ps1_catalog_decode(const void *bytes,size_t size,struct nx_ps1_catalog *out)
{
    const unsigned char *data=bytes;struct nx_ps1_catalog c;unsigned char hash[32];size_t at=HEADER;unsigned i;
    if(!out)return -1;
    memset(out,0,sizeof(*out));memset(&c,0,sizeof(c));
    if(!data||size<HEADER||size>NX_PS1_CATALOG_MAX||memcmp(data,"NXPS1C01",8)||
       get(data+8,4)!=HEADER||get(data+12,4)>NX_PS1_RECORDS||get(data+68,4)!=size-HEADER)return -1;
    checksum(data,size,hash);if(memcmp(hash,data+72,32))return -1;
    c.count=(uint32_t)get(data+12,4);c.generation=get(data+16,8);c.next_id=get(data+24,8);
    c.offset=get(data+32,8);c.volume_bytes=get(data+40,8);c.serial=(uint32_t)get(data+48,4);memcpy(c.marker,data+52,16);
    c.records=calloc(NX_PS1_RECORDS,sizeof(*c.records));if(!c.records)return -1;
    for(i=0;i<c.count;i++) {
        struct nx_ps1_record *r=c.records+i;size_t p,t,s;
        if(RECORD>size-at)goto bad;
        r->id=get(data+at,8);r->size=get(data+at+8,8);r->state=(uint32_t)get(data+at+16,4);r->modified=get(data+at+20,8);
        p=(size_t)get(data+at+28,2);t=(size_t)get(data+at+30,2);s=data[at+32];
        if(data[at+33]||data[at+34]||data[at+35]||p>=sizeof(r->path)||t>=sizeof(r->title)||s>=sizeof(r->serial))goto bad;
        memcpy(r->header,data+at+36,20);at+=RECORD;
        if(p+t+s>size-at||memchr(data+at,0,p+t+s))goto bad;
        memcpy(r->path,data+at,p);at+=p;memcpy(r->title,data+at,t);at+=t;memcpy(r->serial,data+at,s);at+=s;
    }
    if(at!=size||!nx_ps1_catalog_valid(&c))goto bad;
    *out=c;return 0;
bad:nx_ps1_catalog_free(&c);return -1;
}
int nx_ps1_catalog_select(const struct nx_ps1_catalog *c,uint64_t id,uint64_t generation,struct nx_ps1_request *out)
{
    unsigned i;
    if(!out)return 0;
    memset(out,0,sizeof(*out));if(!nx_ps1_catalog_valid(c)||generation!=c->generation||!id)return 0;
    for(i=0;i<c->count;i++)if(c->records[i].id==id) {
        const struct nx_ps1_record *r=c->records+i;
        if(r->state!=NX_DISCOVERED||r->size>NX_PS1_IMAGE_MAX||strlen(r->path)>=sizeof(out->path))return 0;
        out->id=id;out->image_bytes=(uint32_t)r->size;out->modified_token=r->modified;
        out->volume_offset=c->offset;out->volume_bytes=c->volume_bytes;out->volume_serial=c->serial;
        memcpy(out->volume_id,c->marker,16);memcpy(out->header_sha1,r->header,20);strcpy(out->path,r->path);
        if(nx_ps1_request_valid(out))return 1;
        memset(out,0,sizeof(*out));return 0;
    }
    return 0;
}
/* Keep edition and directory in the grouping key. Only contiguous, unique
 * numbered members form a set. Titles without an explicit suffix stand alone. */
static unsigned disc_number(const char *title,size_t *length)
{
    size_t n=strlen(title);
    const char *suffix;
    if(n<=9)return 0;
    suffix=title+n-9;
    if(strncasecmp(suffix," (Disc ",7)&&strncasecmp(suffix," (Disk ",7))return 0;
    if(suffix[7]<'1'||suffix[7]>'4'||suffix[8]!=')')return 0;
    *length=n-9;
    return suffix[7]-'0';
}
int nx_ps1_group_find(const struct nx_ps1_catalog *c,unsigned index,struct nx_ps1_group *g)
{
    const struct nx_ps1_record *r=c->records+index;
    unsigned i,mask=0,slot;
    size_t n,m,dir;
    const char *slash=strrchr(r->path,'/');
    memset(g,0,sizeof(*g));
    if(!slash||r->state!=NX_DISCOVERED||!disc_number(r->title,&n))return 0;
    dir=slash-r->path+1;
    for(i=0;i<c->count;++i){
        const struct nx_ps1_record *other=c->records+i;
        const char *end=strrchr(other->path,'/');
        if(other->state!=NX_DISCOVERED||!end||(size_t)(end-other->path+1)!=dir||
           strncasecmp(other->path,r->path,dir))continue;
        slot=disc_number(other->title,&m);
        if(!slot||m!=n||strncasecmp(other->title,r->title,n))continue;
        if(strlen(other->path)>=NX_PS1_PATH_BYTES)return 0;
        if(mask&(1u<<(slot-1)))return 0;
        g->member[slot-1]=i;mask|=1u<<(slot-1);
        if(slot>g->count)g->count=slot;
    }
    if(g->count<2||mask!=(1u<<g->count)-1)return 0;
    memcpy(g->title,c->records[g->member[0]].title,n);
    return 1;
}
int nx_ps1_uri(uint64_t id,char out[40])
{
    static const char digits[]="0123456789abcdef",prefix[]="pfs:/PP.NEXUS.P";unsigned i;
    if(!out)return 0;
    out[0]=0;if(!id)return 0;
    memcpy(out,prefix,sizeof(prefix)-1);for(i=0;i<16;i++)out[sizeof(prefix)-1+i]=digits[(id>>(60-4*i))&15];
    out[sizeof(prefix)-1+16]=0;return 1;
}
int nx_ps1_uri_id(const char *uri,uint64_t *id)
{
    const char prefix[]="pfs:/PP.NEXUS.P";uint64_t v=0;unsigned i;
    if(!id)return 0;
    *id=0;if(!uri||strlen(uri)!=sizeof(prefix)-1+16||memcmp(uri,prefix,sizeof(prefix)-1))return 0;
    for(i=sizeof(prefix)-1;uri[i];i++) {
        unsigned c=(unsigned char)uri[i];
        if(c>='0'&&c<='9')c-='0';else if(c>='a'&&c<='f')c=c-'a'+10;else return 0;
        v=(v<<4)|c;
    }
    if(!v)return 0;
    *id=v;return 1;
}
