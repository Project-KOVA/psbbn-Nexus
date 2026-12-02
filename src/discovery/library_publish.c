/* SPDX-License-Identifier: MIT. Publish only Nexus-owned rows in one transaction. */
#include "nexus_library.h"
#include "nexus_library_policy.h"
#include <stdio.h>
#include <string.h>
static char sql[4096];
static int quote(char *out,size_t capacity,const char *in)
{
    size_t used=0;
    if(!capacity)return 0;
    while(*in) {
        unsigned char c=(unsigned char)*in++;
        if(c>=0xf0) { in+=3; c='?'; } /* Legacy stock label renderer. */
        if(used+2>=capacity)return 0;
        out[used++]=(char)c; if(c=='\'')out[used++]='\'';
    }
    out[used]=0;return 1;
}
int nx_library_publish(const struct nx_catalog *c,const struct nx_launch_source *source,int (*query)(void *,const char *),void *context,const unsigned *core_masks,unsigned *published)
{
    unsigned i,j,count=0; char title[2*NX_TITLE_BYTES+1],uri[40],resource[80],token[NX_LIBRARY_TOKEN_BYTES],game_id[33];
    struct nx_launch_request r;
    int mmce=source&&!strcmp(source->source,"nexus-mmce");
    const char *note=mmce?"Nexus MMCE":source&&source->usb?"Nexus USB preview":"Nexus library v2";
    *published=0;
    if(!c||!query||c->count>NX_LIBRARY_MAX_RECORDS||(c->count&&!c->records)||!nx_utf8(c->source,sizeof(c->source)))return -1;
    for(i=0;i<c->count;i++) {
        const struct nx_record *g=c->records+i;
        if(!g->id||!nx_utf8(g->title,sizeof(g->title))||!nx_utf8(g->path,sizeof(g->path))||
           !nx_utf8(g->game_id,sizeof(g->game_id)))return -1;
        for(j=0;j<i;j++)if(c->records[j].id==g->id)return -1;
    }
    if(query(context,"begin transaction"))return -1;
    snprintf(sql,sizeof(sql),"delete from sce_game where note = '%s'",note);
    if(query(context,sql))goto fail;
    for(i=0;i<c->count;i++) {
        const struct nx_record *g=c->records+i;
        int launchable=g->state==NX_DISCOVERED&&g->stable==2&&g->probe_result==NX_ISO_OK;
        unsigned cores=core_masks?core_masks[i]:NX_CORE_BOTH;
        size_t title_length=strlen(g->title);
        const char *source_label=source&&source->usb&&
            (title_length<6||strcmp(g->title+title_length-6," (USB)"))?" (USB)":"";
        int size;
        memset(&r,0,sizeof(r));r.version=1;r.record_id=g->id;r.size=g->size;
        if(source)r.volume=*source;
        r.modified_token=g->mtime_ns;
        memcpy(r.game_id,g->game_id,sizeof(r.game_id));memcpy(r.relative_path,g->path,sizeof(r.relative_path));
        /* The final token is generated after real source/file validation on X. */
        if(cores>NX_CORE_BOTH)goto fail;
        if(!cores||(launchable&&!nx_library_token(&r,"NX1000",token)))launchable=0;
        if(!nx_library_uri(g->id,uri)||!quote(title,sizeof(title),g->title)||!quote(game_id,sizeof(game_id),g->game_id))goto fail;
        if(launchable)snprintf(resource,sizeof(resource),"pfs:/PP.NEXUS.%s/res",g->game_id);
        else resource[0]=0;
        size=snprintf(sql,sizeof(sql),
          "insert into sce_game(type,key_flag,inst_size,title,title_id,title_sub_id,release_date,developer_id,publisher_id,note,content_web,install_date,table_version,version,uri,resource_path,image_topviewflag,image_type,image_count,image_viewsec,copyright_viewflag,copyright_imgcount,genre,parental_lock,effective_date,expire_date,area,violence_flag,content_type,content_subtype,content_attr) values(0,0,%llu,'%s%s%s','%s','NXL:%llu','','','','%s','','',1,1,'%s','%s',0,0,0,600,0,0,'',0,'0','0','J',0,255,0,0)",
          (unsigned long long)(g->size/1024),title,source_label,!launchable?" [Unavailable]":cores==NX_CORE_OPL?" [OPL only]":cores==NX_CORE_NEUTRINO?" [Neutrino only]":"",game_id,
          (unsigned long long)g->id,note,uri,resource);
        if(size<0||(size_t)size>=sizeof(sql)||query(context,sql))goto fail;
        count++;
    }
    if(query(context,"commit"))goto fail;
    *published=count;return 0;
fail:
    query(context,"rollback");return -1;
}
