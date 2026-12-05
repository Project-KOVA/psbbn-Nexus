/* SPDX-License-Identifier: MIT. PS1 rows have their own stable namespace. */
#include "nexus_ps1_library.h"
#include <stdio.h>
#include <string.h>
static int quote(char *out,size_t bytes,const char *in)
{
    size_t at=0;
    while(*in) {
        unsigned char c=(unsigned char)*in++;
        if(c>=0xf0){in+=3;c='?';}
        if(at+2>=bytes)return 0;
        out[at++]=(char)c;if(c=='\'')out[at++]='\'';
    }
    out[at]=0;return 1;
}
int nx_ps1_publish(const struct nx_ps1_catalog *c,const unsigned char *available,
                   int (*query)(void *,const char *),void *context,unsigned *published)
{
    unsigned i;char sql[4096],title[2*NX_TITLE_BYTES+1],uri[40],resource[160];
    if(!published)return -1;
    *published=0;if(!nx_ps1_catalog_valid(c)||!available||!query)return -1;
    if(query(context,"begin transaction"))return -1;
    if(query(context,"delete from sce_game where note = 'Nexus PS1 library v1'"))goto fail;
    for(i=0;i<c->count;i++) {
        const struct nx_ps1_record *r=c->records+i;int n;
        struct nx_ps1_group group;
        int grouped=nx_ps1_group_find(c,i,&group);
        if(grouped&&i!=group.member[0])continue;
        if(!nx_ps1_uri(r->id,uri)||!quote(title,sizeof(title),grouped?group.title:r->title))goto fail;
        n=snprintf(resource,sizeof(resource),"file:" NX_PS1_ROOT "/art/%016llx",(unsigned long long)r->id);
        if(n<0||n>=(int)sizeof(resource))goto fail;
        n=snprintf(sql,sizeof(sql),
            "insert into sce_game(type,key_flag,inst_size,title,title_id,title_sub_id,release_date,developer_id,publisher_id,note,content_web,install_date,table_version,version,uri,resource_path,image_topviewflag,image_type,image_count,image_viewsec,copyright_viewflag,copyright_imgcount,genre,parental_lock,effective_date,expire_date,area,violence_flag,content_type,content_subtype,content_attr) values(0,0,%llu,'%s%s','%s','NXP:%llu','','','','Nexus PS1 library v1','','',1,1,'%s','%s',0,0,0,600,0,0,'',0,'0','0','J',0,255,0,0)",
            (unsigned long long)(r->size/1024),title,available[i]?"":" [Unavailable]",r->serial,
            (unsigned long long)r->id,uri,resource);
        if(n<0||n>=(int)sizeof(sql)||query(context,sql))goto fail;
        ++*published;
    }
    if(query(context,"commit"))goto fail;
    return 0;
fail:query(context,"rollback");return -1;
}
