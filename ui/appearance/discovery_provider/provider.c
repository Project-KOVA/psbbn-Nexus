/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Isolated preview bridge. Fixed APIs are checked against the byte-matched
 * open-bn English control; no signed script or existing UI source is changed.
 */
#include "nexus_collection_provider.h"
#include "provider_api.h"
#include <stddef.h>
#include <stdint.h>
#ifdef NX_PROVIDER_HOST_TEST
#include <stdlib.h>
#include <string.h>
#endif
extern uintptr_t provider_call(uintptr_t entry,uintptr_t a0,uintptr_t a1,uintptr_t a2,uintptr_t a3);
extern uintptr_t provider_call5(uintptr_t entry,uintptr_t a0,uintptr_t a1,uintptr_t a2,uintptr_t a3,uintptr_t a4);
extern int provider_open(const char *path);
extern int provider_read(int fd,void *data,unsigned bytes);
extern int provider_close(int fd);
volatile unsigned nexus_provider_debug[16];
volatile char nexus_title_debug[2][256];
static int pending;
static void *library_script;
static int library_scene;
static int library_album;
static int library_owner;
#ifndef NX_PROVIDER_HOST_TEST
void *memcpy(void *out,const void *in,size_t n){unsigned char *d=out;const unsigned char *s=in;while(n--)*d++=*s++;return out;}
void *memset(void *out,int c,size_t n){unsigned char *d=out;while(n--)*d++=(unsigned char)c;return out;}
size_t strlen(const char *s){size_t n=0;while(s[n])n++;return n;}
int strcmp(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return (unsigned char)*a-(unsigned char)*b;}
int memcmp(const void *a,const void *b,size_t n){const unsigned char *x=a,*y=b;while(n--){if(*x!=*y)return *x-*y;x++;y++;}return 0;}
void *memchr(const void *data,int c,size_t n){const unsigned char *s=data;while(n--){if(*s==(unsigned char)c)return (void *)s;s++;}return NULL;}
char *strchr(const char *s,int c){do{if(*s==(char)c)return (char *)s;}while(*s++);return NULL;}
void *malloc(size_t size){if(size>2u*1024u*1024u)return NULL;return (void *)provider_call(NX_SQL_MALLOC,size,0,0,0);}
void free(void *p){if(p)provider_call(NX_SQL_FREE,(uintptr_t)p,0,0,0);}
void *calloc(size_t count,size_t size){void *p;if(count&&size>2u*1024u*1024u/count)return NULL;size*=count;p=malloc(size);if(p)memset(p,0,size);return p;}
#endif
static int game_script(void *amx)
{
    const uint32_t *base=*(const uint32_t **)amx;
    return base&&base[3]==2788&&base[4]==89048;
}
static unsigned schema_count,schema_bad;
static const char *columns[]={"type","key_flag","inst_size","title","title_id","title_sub_id","release_date","developer_id","publisher_id","note","content_web","install_date","table_version","version","uri","resource_path","image_topviewflag","image_type","image_count","image_viewsec","copyright_viewflag","copyright_imgcount","genre","parental_lock","effective_date","expire_date","area","violence_flag","content_type","content_subtype","content_attr"};
static int schema(void *context,int argc,char **values,char **names)
{
    (void)context;(void)names;
    if(argc<2||!values[1]||schema_count>=31||strcmp(values[1],columns[schema_count]))schema_bad=1;
    schema_count++;return 0;
}
static int query(void *database,const char *sql)
{
    char *error=NULL;int result=(int)provider_call5(NX_SQL_EXEC,(uintptr_t)database,(uintptr_t)sql,0,0,(uintptr_t)&error);
    if(error)free(error);
    return result;
}
static void refresh(void)
{
    struct nx_catalog catalog;unsigned char *data=NULL;void *database=NULL;char *error=NULL;
    int fd=-1,n;size_t used=0;unsigned count=0;memset(&catalog,0,sizeof(catalog));
    nexus_provider_debug[2]=1;
    fd=provider_open("/opt0/bn/nexus-v05/games.nxc");if(fd<0)goto end;
    data=malloc(NX_MAX_CATALOG_BYTES+1);if(!data)goto end;
    while(used<=NX_MAX_CATALOG_BYTES) {
        n=provider_read(fd,data+used,(unsigned)(NX_MAX_CATALOG_BYTES+1-used));
        if(n<0)goto end;
        if(!n)break;
        used+=(size_t)n;
    }
    if(used>NX_MAX_CATALOG_BYTES||nx_catalog_decode(data,used,&catalog))goto end;
    nexus_provider_debug[2]=2;nexus_provider_debug[3]=(unsigned)catalog.generation;
    database=(void *)provider_call(NX_SQL_OPEN,(uintptr_t)"/opt1/database/sqlite/game.db",0666,(uintptr_t)&error,0);
    if(error){free(error);error=NULL;}if(!database)goto end;
    schema_count=schema_bad=0;
    n=(int)provider_call5(NX_SQL_EXEC,(uintptr_t)database,(uintptr_t)"pragma table_info(sce_game)",(uintptr_t)schema,0,(uintptr_t)&error);
    if(error){free(error);error=NULL;}
    nexus_provider_debug[5]=schema_count;
    if(n||schema_bad||schema_count!=31)goto end;
    nexus_provider_debug[2]=3;
    if(nx_collection_publish(&catalog,query,database,&count))goto end;
    nexus_provider_debug[2]=4;nexus_provider_debug[4]=count;
end:
    if(database)provider_call(NX_SQL_CLOSE,(uintptr_t)database,0,0,0);
    if(fd>=0)provider_close(fd);
    nx_catalog_free(&catalog);free(data);
}
int nexus_import_start(void *amx,const int *args)
{
    int result=(int)provider_call(NX_IMPORT_START,(uintptr_t)amx,(uintptr_t)args,0,0);
    if(game_script(amx)) {
        int scene_args[2]={4,0},noargs[1]={0};
        pending=1;library_script=amx;library_album=0;
        library_scene=(int)provider_call(NX_SCENE,(uintptr_t)amx,(uintptr_t)scene_args,0,0);
        library_owner=(int)provider_call(NX_SELF,(uintptr_t)amx,(uintptr_t)noargs,0,0);
        nexus_provider_debug[0]++;
    }
    return result;
}
int nexus_import_status(void *amx,const int *args)
{
    int result=(int)provider_call(NX_IMPORT_STATUS,(uintptr_t)amx,(uintptr_t)args,0,0);
    if(!result&&pending&&game_script(amx)){pending=0;nexus_provider_debug[1]++;refresh();}
    return result;
}
static int *address(void *amx,int offset)
{
    int *p=NULL;provider_call(NX_AMX_ADDRESS,(uintptr_t)amx,(unsigned)offset,(uintptr_t)&p,0);return p;
}
static void cell_text(const int *cells,char *out,unsigned capacity)
{
    unsigned i;int packed=(unsigned)cells[0]>255;
    for(i=0;i+1<capacity;i++) {
        unsigned c=packed?((unsigned)cells[i/4]>>(24-8*(i%4)))&255u:(unsigned)cells[i];
        out[i]=(char)c;if(!c)return;
    }
    out[capacity-1]=0;
}
int nexus_data(void *amx,const int *args)
{
    int result=(int)provider_call(NX_GET_TITLE_DATA,(uintptr_t)amx,(uintptr_t)args,0,0);
    if(args[0]==16&&args[1]>=0&&args[1]<2&&args[2]==4&&args[4]>=256&&game_script(amx)) {
        int *cells=address(amx,args[3]);
        int *album=library_script?address(library_script,2056):NULL;
        if(album&&*album>0){library_album=*album;nexus_provider_debug[14]=(unsigned)library_album;}
        if(cells){cell_text(cells,(char *)nexus_title_debug[args[1]],256);nexus_provider_debug[7]|=1u<<(unsigned)args[1];}
    }
    return result;
}
int nexus_pad(void *amx,const int *args)
{
    int result=(int)provider_call(NX_PAD_STATE,(uintptr_t)amx,(uintptr_t)args,0,0);
    int *type,*cursor,*album,*buffer=NULL,*buttons[4],offset=0,index,owner,scene;
    char sub_id[64],note[64];unsigned i,events=0;int noargs[1]={0},scene_args[2]={4,0};
    if(args[0]!=20||!library_script||!library_album)return result;
    for(i=0;i<4;i++){buttons[i]=address(amx,args[i+1]);if(buttons[i])events|=(unsigned)*buttons[i];}
    if(!(events&0x2000u))return result;
    nexus_provider_debug[15]++;
    scene=(int)provider_call(NX_SCENE,(uintptr_t)amx,(uintptr_t)scene_args,0,0);
    if(scene!=library_scene)return result;
    owner=(int)provider_call(NX_SELF,(uintptr_t)amx,(uintptr_t)noargs,0,0);
    nexus_provider_debug[12]=(unsigned)owner;nexus_provider_debug[13]=(unsigned)scene;
    if(owner!=library_album&&owner!=library_owner)return result;
    type=address(library_script,2588);cursor=address(library_script,2048);album=address(library_script,2056);
    if(!type||!cursor||!album||*type||*cursor!=*album)return result;
    nexus_provider_debug[8]++;nexus_provider_debug[9]=(unsigned)owner;nexus_provider_debug[10]=(unsigned)*album;
    {int a[3]={8,*album,5752};index=(int)provider_call(NX_GET_PUBVAR,(uintptr_t)library_script,(uintptr_t)a,0,0);}
    nexus_provider_debug[11]=(unsigned)index;
    if(index<0||provider_call(NX_AMX_ALLOT,(uintptr_t)library_script,64,(uintptr_t)&offset,(uintptr_t)&buffer)||!buffer)return result;
    buffer[0]=0;
    {int a[5]={16,index,6,offset,64};provider_call(NX_GET_TITLE_DATA,(uintptr_t)library_script,(uintptr_t)a,0,0);}
    cell_text(buffer,sub_id,sizeof(sub_id));buffer[0]=0;
    {int a[5]={16,index,10,offset,64};provider_call(NX_GET_TITLE_DATA,(uintptr_t)library_script,(uintptr_t)a,0,0);}
    cell_text(buffer,note,sizeof(note));
    provider_call(NX_AMX_RELEASE,(uintptr_t)library_script,(unsigned)offset,0,0);
    if(nx_collection_owned(sub_id,note)) {
        nexus_provider_debug[6]++;
        for(i=0;i<4;i++)if(buttons[i])*buttons[i]=(int)nx_collection_buttons((unsigned)*buttons[i],1,sub_id,note);
    }
    return result;
}
uintptr_t nexus_pad_call(uintptr_t entry,void *amx,uintptr_t params,uintptr_t a2,uintptr_t a3)
{
    if(entry==NX_PAD_STATE)return (uintptr_t)nexus_pad(amx,(const int *)params);
    return provider_call(entry,(uintptr_t)amx,params,a2,a3);
}
