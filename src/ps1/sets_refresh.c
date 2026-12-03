/* SPDX-License-Identifier: MIT. Publish only content-addressed PsxCore sets. */
#include "nexus_ps1_library.h"
#include "nexus_vmc_create.h"
#include <string.h>

static int ensure_set(const char *name,const unsigned char raw[1408],unsigned *created)
{
    FIL file;
    UINT bytes;
    unsigned char check[1408];
    FRESULT result=f_open(&file,name,FA_READ);
    int ok;
    if(result==FR_NO_FILE||result==FR_NO_PATH) {
        nx_vmc_begin_publish();
        if(result==FR_NO_PATH && f_mkdir("0:/POPS/NEXUS_DISCSETS")!=FR_OK)return -1;
        if(f_open(&file,name,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return -1;
        ok=f_write(&file,raw,sizeof(check),&bytes)==FR_OK && bytes==sizeof(check);
        if(f_close(&file)!=FR_OK||!ok)return -1;
        ++*created;
        result=f_open(&file,name,FA_READ);
    }
    if(result!=FR_OK)return -1;
    ok=f_size(&file)==sizeof(check)&&f_read(&file,check,sizeof(check),&bytes)==FR_OK&&
       bytes==sizeof(check)&&!memcmp(check,raw,sizeof(check));
    return f_close(&file)==FR_OK&&ok?0:-1;
}

int nx_ps1_publish_sets(struct nx_exfat *volume,void *context)
{
    struct nx_ps1_catalog *c=context;
    struct nx_ps1_group group;
    struct nx_ps1_request r;
    unsigned char raw[1408],marker[16];
    char path[98]="0:";
    unsigned i,slot,mode,created=0;
    if(volume->offset!=c->offset||volume->length!=c->volume_bytes||volume->serial!=c->serial||
       nx_ps1_marker(volume,marker)||memcmp(marker,c->marker,sizeof(marker)))return NX_VMC_CREATE_SOURCE;
    for(i=0;i<c->count;++i) {
        if(!nx_ps1_group_find(c,i,&group)||group.member[0]!=i)continue;
        if(nx_ps1_prepare_set(volume,c,&group,raw))return NX_VMC_CREATE_IO;
        for(slot=0;slot<group.count;++slot) {
            if(!nx_ps1_catalog_select(c,c->records[group.member[slot]].id,c->generation,&r))return NX_VMC_CREATE_SOURCE;
            r.id=c->records[i].id;
            for(mode=0;mode<=NX_PS1_CARD_SHARED;++mode) {
                r.card_mode=mode;
                if(nx_ps1_bind_set(&r,slot,raw)||
                   !nx_ps1_descriptor_path(r.set_sha256,path+2)||ensure_set(path,raw,&created))
                    return NX_VMC_CREATE_IO;
            }
        }
    }
    return created?NX_VMC_CREATED:NX_VMC_CREATE_EXISTS;
}
