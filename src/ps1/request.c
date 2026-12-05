/* SPDX-License-Identifier: MIT */
#include "nexus_ps1.h"
#include <stdio.h>
#include <string.h>

static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static size_t bounded(const char *p, size_t limit)
{
    size_t n=0;
    if(!p)return limit;
    while(n<limit && p[n])++n;
    return n;
}
static int present(const unsigned char *p,size_t bytes)
{
    unsigned value=0;
    while(bytes--)value|=*p++;
    return value!=0;
}
static int path_valid(const char *p)
{
    size_t n=bounded(p,NX_PS1_PATH_BYTES),i=5,start=5;
    if(n==NX_PS1_PATH_BYTES || n<10 || memcmp(p,"POPS/",5))return 0;
    if(p[n-4]!='.' || (p[n-3]!='v'&&p[n-3]!='V') ||
       (p[n-2]!='c'&&p[n-2]!='C') || (p[n-1]!='d'&&p[n-1]!='D'))return 0;
    while(i<=n) {
        unsigned char c=(unsigned char)p[i];
        if(!c || c=='/') {
            size_t count=i-start;
            if(!count || (count==1&&p[start]=='.') ||
               (count==2&&p[start]=='.'&&p[start+1]=='.'))return 0;
            start=++i;
        } else if(c<32 || c==127 || strchr(":\\*?\"<>|",c))return 0;
        else if(c<128)++i;
        else {
            /* Reject overlong UTF-8, surrogates and out-of-range codepoints. */
            unsigned bytes=c>=0xc2&&c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:0;
            unsigned j;
            if(!bytes || bytes>n-i)return 0;
            for(j=1;j<bytes;++j)if(((unsigned char)p[i+j]&0xc0)!=0x80)return 0;
            if((c==0xe0&&(unsigned char)p[i+1]<0xa0) || (c==0xed&&(unsigned char)p[i+1]>=0xa0) ||
               (c==0xf0&&(unsigned char)p[i+1]<0x90) || (c==0xf4&&(unsigned char)p[i+1]>=0x90))return 0;
            i+=bytes;
        }
    }
    return 1;
}
static int native_fields_valid(const struct nx_ps1_request *r)
{
    return r && r->id && r->card_mode<=NX_PS1_CARD_MODE_MAX &&
        (!(r->card_mode & NX_PS1_CARD_PHYSICAL_READ) || !present(r->set_sha256,32)) &&
        r->image_bytes>0x100000u && r->image_bytes<=NX_PS1_IMAGE_MAX &&
        !((r->image_bytes-0x100000u)%2352u) &&
        present(r->volume_id,16) && present(r->header_sha1,20) && path_valid(r->path);
}
int nx_ps1_request_valid(const struct nx_ps1_request *r)
{
    return native_fields_valid(r) && r->volume_offset && !(r->volume_offset&511u) &&
        r->volume_bytes>=r->image_bytes && !(r->volume_bytes&511u) &&
        r->volume_offset<=UINT64_MAX-r->volume_bytes &&
        r->modified_token<=UINT64_C(0xffffffffffff);
}
static void put(unsigned char *p,uint64_t value,unsigned bytes)
{
    while(bytes--){*p++=(unsigned char)value;value>>=8;}
}
static uint64_t get(const unsigned char *p,unsigned bytes)
{
    uint64_t value=0;
    while(bytes)value=(value<<8)|p[--bytes];
    return value;
}
/* Set receipts carry only the native identity. Linux checks the full geometry
 * and timestamps before issuing either receipt. Omitting the constant POPS/
 * prefix preserves the 66-byte selected-path limit in the 176-byte handoff. */
static int set_encode(const struct nx_ps1_request *r,char *out)
{
    unsigned char raw[81];unsigned i,at=5;
    if(!native_fields_valid(r))return 0;
    put(raw,r->id,8);put(raw+8,r->image_bytes,4);raw[12]=(unsigned char)r->card_mode;
    memcpy(raw+13,r->volume_id,16);memcpy(raw+29,r->header_sha1,20);memcpy(raw+49,r->set_sha256,32);
    memcpy(out,"NXP3|",5);
    for(i=0;i<sizeof(raw);i+=3) {
        unsigned v=(unsigned)raw[i]<<16|(unsigned)raw[i+1]<<8|raw[i+2];
        out[at++]=alphabet[v>>18];out[at++]=alphabet[(v>>12)&63];
        out[at++]=alphabet[(v>>6)&63];out[at++]=alphabet[v&63];
    }
    out[at++]='|';strcpy(out+at,r->path+5);
    return 1;
}
static int set_decode(const char *token,size_t length,struct nx_ps1_request *out)
{
    struct nx_ps1_request r;
    unsigned char raw[81];unsigned i,at=0;
    if(length<=114 || length-114>NX_PS1_PATH_BYTES-6 || token[113]!='|')return 0;
    for(i=5;i<113;i+=4) {
        unsigned j,v=0;
        for(j=0;j<4;++j) {
            const char *p=strchr(alphabet,token[i+j]);
            if(!p)return 0;
            v=(v<<6)|(unsigned)(p-alphabet);
        }
        raw[at++]=(unsigned char)(v>>16);raw[at++]=(unsigned char)(v>>8);raw[at++]=(unsigned char)v;
    }
    memset(&r,0,sizeof(r));
    r.id=get(raw,8);r.image_bytes=(uint32_t)get(raw+8,4);r.card_mode=raw[12];
    memcpy(r.volume_id,raw+13,16);memcpy(r.header_sha1,raw+29,20);memcpy(r.set_sha256,raw+49,32);
    strcpy(r.path,"POPS/");strcpy(r.path+5,token+114);
    if(!present(r.set_sha256,32)||!native_fields_valid(&r))return 0;
    *out=r;return 1;
}
int nx_ps1_token_encode(const struct nx_ps1_request *r,char out[NX_PS1_TOKEN_BYTES])
{
    unsigned char raw[78]={0};unsigned i,at=5;
    if(!out)return 0;
    out[0]=0;
    if(!nx_ps1_request_valid(r))return 0;
    if(present(r->set_sha256,32))return set_encode(r,out);
    put(raw,r->id,8);put(raw+8,r->image_bytes,4);put(raw+12,r->modified_token,8);
    put(raw+20,r->volume_offset,8);put(raw+28,r->volume_bytes,8);put(raw+36,r->volume_serial,4);
    memcpy(raw+40,r->volume_id,16);memcpy(raw+56,r->header_sha1,20);
    raw[76]=(unsigned char)r->card_mode;
    memcpy(out,r->card_mode & NX_PS1_CARD_PHYSICAL ? "NXP4|" :
        r->card_mode==NX_PS1_CARD_SHARED ? "NXP2|" : "NXP1|",5);
    for(i=0;i<78;i+=3) {
        unsigned v=(unsigned)raw[i]<<16|(unsigned)raw[i+1]<<8|raw[i+2];
        out[at++]=alphabet[v>>18];out[at++]=alphabet[(v>>12)&63];
        out[at++]=i==75&&!r->card_mode?'=':alphabet[(v>>6)&63];out[at++]=i==75?'=':alphabet[v&63];
    }
    out[at++]='|';memcpy(out+at,r->path,strlen(r->path)+1);
    return 1;
}
int nx_ps1_token_decode(const char *token,struct nx_ps1_request *out)
{
    struct nx_ps1_request r;unsigned char raw[78];char canonical[NX_PS1_TOKEN_BYTES];
    size_t n=bounded(token,NX_PS1_TOKEN_BYTES);unsigned i,at=0;int has_mode;
    if(!out)return 0;
    memset(out,0,sizeof(*out));memset(&r,0,sizeof(r));
    if(n<NX_PS1_TOKEN_BYTES && n>=5 && !memcmp(token,"NXP3|",5))return set_decode(token,n,out);
    if(n==NX_PS1_TOKEN_BYTES || n<120 ||
       (memcmp(token,"NXP1|",5)&&memcmp(token,"NXP2|",5)&&memcmp(token,"NXP4|",5)) || token[109]!='|')return 0;
    has_mode=token[3]!='1';
    for(i=5;i<109;i+=4) {
        unsigned j,v=0;
        for(j=0;j<4;++j) {
            const char *p=strchr(alphabet,token[i+j]);
            if(i==105&&j>=(has_mode?3u:2u)) {if(token[i+j]!='=')return 0;v<<=6;}
            else {if(!p || !*p)return 0;v=(v<<6)|(unsigned)(p-alphabet);}
        }
        raw[at++]=(unsigned char)(v>>16);raw[at++]=(unsigned char)(v>>8);raw[at++]=(unsigned char)v;
    }
    r.id=get(raw,8);r.image_bytes=(uint32_t)get(raw+8,4);r.modified_token=get(raw+12,8);
    r.card_mode=raw[76];
    r.volume_offset=get(raw+20,8);r.volume_bytes=get(raw+28,8);r.volume_serial=(uint32_t)get(raw+36,4);
    memcpy(r.volume_id,raw+40,16);memcpy(r.header_sha1,raw+56,20);memcpy(r.path,token+110,n-110+1);
    /* Reject noncanonical padding bits as well as malformed paths/fields. */
    if(!nx_ps1_token_encode(&r,canonical) || strcmp(canonical,token))return 0;
    *out=r;return 1;
}
int nx_ps1_selected_match(const struct nx_ps1_request *a,const struct nx_ps1_request *b)
{
    return nx_ps1_request_valid(a) && nx_ps1_request_valid(b) && a->id==b->id && a->card_mode==b->card_mode &&
        a->image_bytes==b->image_bytes && a->modified_token==b->modified_token &&
        a->volume_offset==b->volume_offset && a->volume_bytes==b->volume_bytes &&
        a->volume_serial==b->volume_serial && !strcmp(a->path,b->path) &&
        !memcmp(a->volume_id,b->volume_id,16) && !memcmp(a->header_sha1,b->header_sha1,20) &&
        !memcmp(a->set_sha256,b->set_sha256,32);
}
int nx_ps1_descriptor_path(const unsigned char digest[32],char out[96])
{
    static const char hex[]="0123456789abcdef";
    static const char prefix[]="/POPS/NEXUS_DISCSETS/";
    unsigned i,at=sizeof(prefix)-1;
    if(!present(digest,32))return 0;
    memcpy(out,prefix,at);
    for(i=0;i<32;++i){out[at++]=hex[digest[i]>>4];out[at++]=hex[digest[i]&15];}
    strcpy(out+at,".bin");return 1;
}
int nx_ps1_arguments_build(const struct nx_ps1_request *r,struct nx_ps1_arguments *out)
{
    static const char digits[]="0123456789abcdef";
    char key[17];unsigned i;
    if(!out)return 0;
    memset(out,0,sizeof(*out));
    if(!native_fields_valid(r))return 0;
    for(i=0;i<16;++i)key[i]=digits[(r->id>>(60-4*i))&15];
    key[16]=0;
    snprintf(out->file,sizeof(out->file),"mass0:/%s",r->path);
    for(i=0;i<2;++i) {
        if(r->card_mode & NX_PS1_CARD_SHARED)
            snprintf(out->cards[i],sizeof(out->cards[i]),NX_PS1_SHARED_DIR "/card%u.vmc",i);
        else snprintf(out->cards[i],sizeof(out->cards[i]),"/POPS/CARDS/NX_%s/card%u.vmc",key,i);
    }
    for(i=0;i<16;++i){out->volume[2*i]=digits[r->volume_id[i]>>4];out->volume[2*i+1]=digits[r->volume_id[i]&15];}
    out->argv[0]=(char *)NX_PS1_EXEC;
    out->argv[1]="--file";out->argv[2]=out->file;
    out->argv[3]="--backend";out->argv[4]="ata";
    out->argv[5]="--device";out->argv[6]="0";
    out->argv[7]="--card0";out->argv[8]=out->cards[0];
    out->argv[9]="--card1";out->argv[10]=out->cards[1];
    out->argv[11]="--volume-id";out->argv[12]=out->volume;
    out->argv[13]="--license";out->argv[14]="--no-code-validation";
    out->argc=15;
    if(r->card_mode & NX_PS1_CARD_PHYSICAL_WRITE) {
        /* The VMC paths identify the disc set's save binding. The bridge
         * serves slot 1 from the physical card instead of opening card0. */
        out->argv[out->argc++]="--physical-card0-write";
    } else if(r->card_mode & NX_PS1_CARD_PHYSICAL_READ) {
        /* Snapshot mode forbids --card0. Keep the selected VMC in slot 2. */
        out->argv[7]="--physical-card0-readonly";
        for(i=8;i<14;++i)out->argv[i]=out->argv[i+1];
        out->argv[--out->argc]=NULL;
    }
    if(nx_ps1_descriptor_path(r->set_sha256,out->descriptor)) {
        out->argv[out->argc++]="--disc-set";
        out->argv[out->argc++]=out->descriptor;
    }
    return 1;
}
