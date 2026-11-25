/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#include "nexus_catalog.h"
#include <string.h>

void nx_scan_init(struct nx_scan *scan,struct nx_catalog *catalog)
{ memset(scan,0,sizeof(*scan));scan->catalog=catalog; }
int nx_scan_observe(struct nx_scan *scan,const char *path,const char *title,
                    uint64_t size,uint64_t mtime,nx_probe_fn probe,void *context)
{
    struct nx_catalog *c=scan->catalog;struct nx_record *r=NULL;uint32_t i;
    int unchanged=0,stable=1,result;struct nx_iso_info info;
    if(!probe||!nx_relative_path(path)||!title[0]||!nx_utf8(title,NX_TITLE_BYTES))return -1;
    for(i=0;i<c->count;i++)if(!strcmp(c->records[i].path,path)){r=c->records+i;break;}
    if(!r) {
        if(c->count==NX_MAX_RECORDS||c->next_id==UINT64_MAX)return -1;
        i=c->count++;r=c->records+i;memset(r,0,sizeof(*r));r->id=c->next_id++;
        strcpy(r->path,path);strcpy(r->title,title);
    }else unchanged=r->size==size&&r->mtime_ns==mtime&&r->state!=NX_MISSING;
    if(scan->seen[i])return -1;
    scan->seen[i]=1;scan->files++;
    r->size=size;r->mtime_ns=mtime;
    r->stable=unchanged?(r->stable<2?r->stable+1:2):1;
    if(!unchanged||r->probe_result==NX_ISO_IO) {
        scan->probed++;memset(&info,0,sizeof(info));
        result=probe(context,&info,&stable);
        if(result<NX_ISO_OK||result>NX_ISO_IO)return -1;
        r->probe_result=(uint32_t)result;
        if(!stable){r->probe_result=NX_ISO_IO;r->stable=0;}
        scan->bytes_read+=info.bytes_read;
        r->game_id[0]=0;r->boot_path[0]=0;
        if(r->probe_result==NX_ISO_OK) {
            if(!nx_utf8(info.game_id,sizeof(info.game_id))||!nx_utf8(info.boot_path,sizeof(info.boot_path)))return -1;
            strcpy(r->game_id,info.game_id);strcpy(r->boot_path,info.boot_path);
        }
    }
    if(r->stable<2)r->state=NX_PENDING;
    else if(r->probe_result==NX_ISO_OK)r->state=NX_DISCOVERED;
    else if(r->probe_result==NX_ISO_IO)r->state=NX_UNREADABLE;
    else r->state=NX_UNRECOGNIZED;
    return 0;
}
void nx_scan_finish(struct nx_scan *scan)
{
    uint32_t i;
    for(i=0;i<scan->catalog->count;i++)if(!scan->seen[i])scan->catalog->records[i].state=NX_MISSING;
}
