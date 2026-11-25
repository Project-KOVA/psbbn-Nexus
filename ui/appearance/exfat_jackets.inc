/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* The stock carousel and Nexus List share one locally published jacket. */
#include "../../include/nexus_jacket.h"

#define JACKET_REFRESH_URI "file:/opt0/bn/script/game/nexus-refresh.xml"

volatile int collection_jacket_refresh_status;
#if defined(__mips__) || defined(TEST_GAME_SETTINGS_IO)
extern int collection_settings_syscall(unsigned,uintptr_t,uintptr_t,uintptr_t);
#else
static int collection_settings_syscall(unsigned call,uintptr_t a,uintptr_t b,uintptr_t c)
{
    (void)call; (void)a; (void)b; (void)c;
    return -2;
}
#endif

static int art_prefix(const char **text,const char *prefix)
{
    const char *p=*text;
    while(*prefix)if(*p++!=*prefix++)return 0;
    *text=p;
    return 1;
}

static int jacket_key(const char *resource,int carousel,char *key)
{
    char id[12];
    const char *p=resource;
    unsigned size=0;
    if(!art_prefix(&p,"pfs:/PP.NEXUS."))return 0;
    while(*p&&*p!='/'&&size<11)id[size++]=*p++;
    id[size]=0;
    return nx_jacket_id(id,key)&&art_prefix(&p,carousel?"/res/jkt_001.png":"/res")&&!*p;
}

static int jacket_uri(const char *resource,int carousel,char *uri)
{
    const char *prefix="file:" NX_JACKET_CACHE "/current/";
    char key[12],*out=uri;
    if(!jacket_key(resource,carousel,key))return 0;
    while(*prefix)*out++=*prefix++;
    for(unsigned i=0;i<11;i++)*out++=key[i];
    prefix=".png";
    do {*out++=*prefix;}while(*prefix++);
    return collection_settings_syscall(4033,(uintptr_t)(uri+5),0,0)==0; /* access(F_OK) */
}

static int jacket_cells(const int *cells,unsigned count,char *path)
{
    if(!cells||!count)return 0;
    int packed=(unsigned)cells[0]>255;
    for(unsigned i=0;i<72&&(packed?i/4:i)<count;i++) {
        unsigned value=packed?((unsigned)cells[i/4]>>((3-i%4)*8))&255:(unsigned)cells[i];
        if(value>127)return 0;
        path[i]=(char)value;
        if(!value)return 1;
    }
    return 0;
}
