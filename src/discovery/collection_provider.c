/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Publish only complete validated catalogs after the original import finishes.
 * Rows have no launch URI; preview native input also gates their launch button.
 */
#include "nexus_collection_provider.h"
#include <string.h>
struct sql_buffer {char text[4096];size_t used;int failed;};
int nx_collection_owned(const char *sub_id,const char *note)
{
    size_t i,n;
    if(!sub_id||!note||strcmp(note,"Nexus discovery v1"))return 0;
    n=strlen(sub_id);
    if(n<5||n>24||memcmp(sub_id,"NXD:",4)||sub_id[4]=='0')return 0;
    for(i=4;i<n;i++)if(sub_id[i]<'0'||sub_id[i]>'9')return 0;
    return 1;
}
unsigned nx_collection_buttons(unsigned buttons,int library,const char *sub_id,const char *note)
{return library&&nx_collection_owned(sub_id,note)?buttons&~0x2000u:buttons;}
static void text(struct sql_buffer *b,const char *s)
{
    size_t n=strlen(s);
    if(n>=sizeof(b->text)-b->used){b->failed=1;return;}
    memcpy(b->text+b->used,s,n+1);b->used+=n;
}
static void number(struct sql_buffer *b,uint64_t value)
{
    char digits[24];unsigned n=0;
    do{digits[n++]=(char)('0'+value%10);value/=10;}while(value);
    while(n){char s[2];s[0]=digits[--n];s[1]=0;text(b,s);}
}
static void quoted(struct sql_buffer *b,const char *s)
{
    text(b,"'");
    while(*s){char one[2];one[0]=*s++;one[1]=0;text(b,one);if(one[0]=='\'')text(b,"'");}
    text(b,"'");
}
static void display_title(struct sql_buffer *b,const char *s)
{
    /* The stock UCS-2 renderer skips surrogate pairs without reducing its
     * glyph count. Keep the full UTF-8 catalog; substitute only its SQL label.
     * nx_collection_publish validates the input before this bounded walk. */
    text(b,"'");
    while(*s) {
        unsigned char lead=(unsigned char)*s;
        if(lead>=0xf0u){text(b,"?");s+=4;}
        else {char one[2];one[0]=*s++;one[1]=0;text(b,one);if(one[0]=='\'')text(b,"'");}
    }
    text(b,"'");
}
int nx_collection_publish(const struct nx_catalog *catalog,nx_collection_query query,void *context,unsigned *published)
{
    unsigned i,count=0;int result=-1;struct sql_buffer b;
    if(!published)return -1;
    *published=0;
    if(!catalog||!query||catalog->count>256||(catalog->count&&!catalog->records)||!catalog->source[0]||!nx_utf8(catalog->source,NX_SOURCE_BYTES))return -1;
    /* Validate every display field before beginning the database transaction. */
    for(i=0;i<catalog->count;i++) {
        const struct nx_record *r=catalog->records+i;
        if(!r->id||!r->title[0]||!nx_utf8(r->title,NX_TITLE_BYTES)||!nx_utf8(r->game_id,16)||!nx_relative_path(r->path))return -1;
        if(r->state==NX_DISCOVERED&&(r->stable!=2||r->probe_result!=NX_ISO_OK))return -1;
    }
    if(query(context,"begin transaction"))return -1;
    if(query(context,"delete from sce_game where title_sub_id like 'NXD:%' and note = 'Nexus discovery v1'"))goto end;
    for(i=0;i<catalog->count;i++) {
        const struct nx_record *r=catalog->records+i;
        if(r->state!=NX_DISCOVERED)continue;
        memset(&b,0,sizeof(b));
        text(&b,"insert into sce_game(type,key_flag,inst_size,title,title_id,title_sub_id,release_date,developer_id,publisher_id,note,content_web,install_date,table_version,version,uri,resource_path,image_topviewflag,image_type,image_count,image_viewsec,copyright_viewflag,copyright_imgcount,genre,parental_lock,effective_date,expire_date,area,violence_flag,content_type,content_subtype,content_attr) values(0,0,");
        number(&b,r->size/1024);text(&b,",");display_title(&b,r->title);text(&b,",");quoted(&b,r->game_id);
        text(&b,",'NXD:");number(&b,r->id);
        text(&b,"','','','','Nexus discovery v1','','',1,1,'','',0,0,0,600,0,0,'',0,'0','0','J',0,255,0,0)");
        if(b.failed||query(context,b.text))goto end;
        count++;
    }
    if(query(context,"commit"))goto end;
    *published=count;result=0;
end:
    if(result)query(context,"rollback");
    return result;
}
