/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#include "nexus_catalog.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#ifndef NX_PATH_ONLY
#define HEADER NX_CATALOG_HEADER_BYTES
#define RECORD NX_CATALOG_RECORD_BYTES
static uint32_t get32(const unsigned char *p)
{ return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static uint64_t get64(const unsigned char *p)
{ return get32(p)|(uint64_t)get32(p+4)<<32; }
static void put32(unsigned char *p,uint32_t v)
{ unsigned i;for(i=0;i<4;i++)p[i]=(unsigned char)(v>>(i*8)); }
static void put64(unsigned char *p,uint64_t v)
{ put32(p,(uint32_t)v);put32(p+4,(uint32_t)(v>>32)); }
static uint32_t crc(const unsigned char *p,size_t n)
{
    uint32_t c=~0u;size_t i;unsigned b;
    for(i=0;i<n;i++) { c^=(i>=48&&i<52)?0:p[i];for(b=0;b<8;b++)c=(c>>1)^(0xedb88320u & (0u-(c&1))); }
    return ~c;
}
#endif
int nx_utf8(const char *s,size_t limit)
{
    size_t at=0;
    while(at<limit && s[at]) {
        unsigned c=(unsigned char)s[at++],n,min;uint32_t value;
        if(c<128) { if(c<32 || c==127)return 0;continue; }
        if(c>=0xc2&&c<=0xdf){n=1;min=0x80;value=c&31;}
        else if(c>=0xe0&&c<=0xef){n=2;min=0x800;value=c&15;}
        else if(c>=0xf0&&c<=0xf4){n=3;min=0x10000;value=c&7;}
        else return 0;
        while(n--) {
            if(at>=limit || ((unsigned char)s[at]&0xc0)!=0x80)return 0;
            value=(value<<6)|((unsigned char)s[at++]&63);
        }
        if(value<min || value>0x10ffff || (value>=0xd800&&value<=0xdfff))return 0;
    }
    return at<limit;
}
int nx_relative_path(const char *s)
{
    const char *component=s,*p;
    if(!*s || !nx_utf8(s,NX_PATH_BYTES) || *s=='/' || strchr(s,'\\'))return 0;
    for(p=s;;p++)if(!*p || *p=='/') {
        size_t n=(size_t)(p-component);
        if(!n || (n==1&&component[0]=='.') || (n==2&&component[0]=='.'&&component[1]=='.'))return 0;
        if(!*p)break;
        component=p+1;
    }
    return 1;
}
#ifndef NX_PATH_ONLY
void nx_catalog_free(struct nx_catalog *c)
{ free(c->records);memset(c,0,sizeof(*c)); }
const char *nx_state_name(uint32_t s)
{
    static const char *names[]={"pending","discovered","missing","unrecognized","unreadable"};
    return s<=NX_UNREADABLE?names[s]:"invalid";
}
static int valid(const struct nx_catalog *c)
{
    uint32_t i,j;
    if(!c->source[0] || !nx_utf8(c->source,NX_SOURCE_BYTES) || !c->next_id ||
        c->count>NX_MAX_RECORDS || (c->count&&!c->records))return 0;
    for(i=0;i<c->count;i++) {
        const struct nx_record *r=c->records+i;
        if(!r->id || r->id>=c->next_id || !nx_relative_path(r->path) ||
            !nx_utf8(r->title,NX_TITLE_BYTES) || !r->title[0] || !nx_utf8(r->game_id,sizeof(r->game_id)) ||
            !nx_utf8(r->boot_path,NX_BOOT_BYTES) || r->state>NX_UNREADABLE ||
            r->probe_result>NX_ISO_IO || r->stable>2 ||
            (r->state==NX_DISCOVERED && (r->probe_result!=NX_ISO_OK || r->stable!=2)))return 0;
        for(j=0;j<i;j++)if(c->records[j].id==r->id || !strcmp(c->records[j].path,r->path))return 0;
    }
    return 1;
}
static uint32_t string_add(unsigned char *strings,size_t *used,const char *s)
{ uint32_t at=(uint32_t)*used;size_t n=strlen(s)+1;memcpy(strings+*used,s,n);*used+=n;return at; }
int nx_catalog_encode(const struct nx_catalog *c,unsigned char **out,size_t *length)
{
    uint32_t i;size_t n,used=0;unsigned char *p,*strings;
    *out=NULL;*length=0;
    if(!valid(c))return -1;
    n=HEADER+(size_t)c->count*RECORD+strlen(c->source)+1;
    for(i=0;i<c->count;i++) {
        const struct nx_record *r=c->records+i;
        n+=strlen(r->path)+strlen(r->title)+strlen(r->game_id)+strlen(r->boot_path)+4;
    }
    if(n>NX_MAX_CATALOG_BYTES)return -1;
    p=calloc(1,n);if(!p)return -1;
    strings=p+HEADER+(size_t)c->count*RECORD;
    memcpy(p,"NXCAT001",8);put32(p+8,1);put32(p+12,HEADER);
    put64(p+16,c->generation);put64(p+24,c->next_id);put32(p+32,c->count);put32(p+36,RECORD);
    put32(p+44,string_add(strings,&used,c->source));
    for(i=0;i<c->count;i++) {
        const struct nx_record *r=c->records+i;unsigned char *row=p+HEADER+(size_t)i*RECORD;
        put64(row,r->id);put64(row+8,r->size);put64(row+16,r->mtime_ns);
        put32(row+24,string_add(strings,&used,r->path));put32(row+28,string_add(strings,&used,r->title));
        put32(row+32,string_add(strings,&used,r->game_id));put32(row+36,string_add(strings,&used,r->boot_path));
        put32(row+40,r->state);put32(row+44,r->probe_result);put32(row+48,r->stable);
    }
    put32(p+40,(uint32_t)used);put32(p+48,crc(p,n));*out=p;*length=n;return 0;
}
static int string_get(const unsigned char *p,size_t n,uint32_t off,char *out,size_t cap)
{
    const unsigned char *end;size_t length;
    if(off>=n)return -1;
    end=memchr(p+off,0,n-off);if(!end)return -1;
    length=(size_t)(end-(p+off));if(length>=cap)return -1;
    memcpy(out,p+off,length+1);return nx_utf8(out,cap)?0:-1;
}
int nx_catalog_decode(const unsigned char *p,size_t n,struct nx_catalog *c)
{
    uint32_t i,count,bytes;size_t base;const unsigned char *strings;
    memset(c,0,sizeof(*c));
    if(n<HEADER || n>NX_MAX_CATALOG_BYTES || memcmp(p,"NXCAT001",8) || get32(p+8)!=1 ||
       get32(p+12)!=HEADER || get32(p+36)!=RECORD || get32(p+48)!=crc(p,n))return -1;
    for(i=52;i<HEADER;i++)if(p[i])return -1;
    count=get32(p+32);bytes=get32(p+40);if(count>NX_MAX_RECORDS)return -1;
    base=HEADER+(size_t)count*RECORD;if(base>n || bytes!=n-base)return -1;
    strings=p+base;
    if(string_get(strings,bytes,get32(p+44),c->source,sizeof(c->source)))return -1;
    c->generation=get64(p+16);c->next_id=get64(p+24);c->count=count;
    c->records=calloc(count?count:1,sizeof(*c->records));if(!c->records)return -1;
    for(i=0;i<count;i++) {
        const unsigned char *row=p+HEADER+(size_t)i*RECORD;struct nx_record *r=c->records+i;unsigned j;
        r->id=get64(row);r->size=get64(row+8);r->mtime_ns=get64(row+16);
        r->state=get32(row+40);r->probe_result=get32(row+44);r->stable=get32(row+48);
        for(j=52;j<RECORD;j++)if(row[j])goto fail;
        if(string_get(strings,bytes,get32(row+24),r->path,sizeof(r->path)) ||
           string_get(strings,bytes,get32(row+28),r->title,sizeof(r->title)) ||
           string_get(strings,bytes,get32(row+32),r->game_id,sizeof(r->game_id)) ||
           string_get(strings,bytes,get32(row+36),r->boot_path,sizeof(r->boot_path)))goto fail;
    }
    if(!valid(c))goto fail;
    return 0;
fail:
    nx_catalog_free(c);return -1;
}
#endif
