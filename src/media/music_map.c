#include "music_map.h"
#include "mp3_stream.h"
#include <string.h>
/* This libc entry is absent from the stock player's import table. */
#ifdef NXMP3_FREESTANDING
void *memchr(const void *data,int value,size_t size)
{
    const unsigned char *p=data;size_t i;
    for(i=0;i<size;++i)if(p[i]==(unsigned char)value)return (void *)(p+i);
    return 0;
}
#endif
static uint32_t get32(const unsigned char *p)
{return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
uint32_t nxmp3_crc(uint32_t c,const unsigned char *p,unsigned int n)
{
    unsigned int i,b;
    for(i=0;i<n;++i){c^=p[i];for(b=0;b<8;++b)c=(c>>1)^(0xedb88320u&(0u-(c&1)));}
    return c;
}
int nxmp3_alias(const char *path,uint32_t *album,uint32_t *track)
{
    static const char prefix[]=NXMP3_MANAGED_ROOT;
    unsigned int i;uint32_t id=0,n;int kind;
    if(!path||strncmp(path,prefix,sizeof(prefix)-1))return 0;
    path+=sizeof(prefix)-1;
    if(*path!='A'&&*path!='R')return 0;
    kind=*path++=='R'?2:1;
    if(strlen(path)!=20)return -1;
    for(i=0;i<8;++i){
        unsigned int c=(unsigned char)path[i];
        if(c>='0'&&c<='9')c-='0';else if(c>='a'&&c<='f')c=c-'a'+10;
        else return -1;
        id=(id<<4)|c;
    }
    if(strncmp(path+8,"/track",6)||path[14]<'0'||path[14]>'9'||path[15]<'0'||path[15]>'9'||
       (strcmp(path+16,".pcm")&&strcmp(path+16,".mp3")))return -1;
    n=(uint32_t)(path[14]-'0')*10+(uint32_t)(path[15]-'0');
    if(!id||!n)return -1;
    *album=id;*track=n;return kind;
}
static int relative(const char *p)
{
    const char *start=p;
    if(!*p||*p=='/')return 0;
    for(;;++p){
        if((unsigned char)*p<32 && *p)return 0;
        if(*p=='\\'||*p==':'||*p==127)return 0;
        if(!*p||*p=='/'){
            int n=(int)(p-start);
            if(!n||(n==1&&start[0]=='.')||(n==2&&start[0]=='.'&&start[1]=='.'))return 0;
            if(!*p)return 1;
            start=p+1;
        }
    }
}
int nxmp3_record_decode(const unsigned char *p,nxmp3_record *r)
{
    unsigned int n=get32(p+40),i;
    memset(r,0,sizeof(*r));
    r->album=get32(p);r->track=get32(p+4);r->source=get32(p+8);r->bytes=get32(p+12);
    r->pcm_bytes=get32(p+16);r->prefix_crc=get32(p+20);r->serial=get32(p+24);
    r->modified=get32(p+32)|(uint64_t)get32(p+36)<<32;
    if(!r->album||!r->track||r->track>99||r->source>1||!r->bytes||r->bytes>NXMP3_MAX_FILE||
       !r->pcm_bytes||r->pcm_bytes>NXMP3_MAX_PCM||r->pcm_bytes%4||!n||n>=sizeof(r->path)||p[48+n])return -1;
    for(i=0;i<n;++i)if(!p[48+i])return -1;
    memcpy(r->path,p+48,n+1);
    if(r->source==0){
        static const char root[]="/opt2/MusicCh/contents/NEXUS_MP3/files/";
        if(strncmp(r->path,root,sizeof(root)-1)||!relative(r->path+sizeof(root)-1))return -1;
    }else if(strncmp(r->path,"Music/",6)||!relative(r->path)||!r->serial)return -1;
    return 0;
}
