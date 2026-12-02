/* SPDX-License-Identifier: MIT. Approved frame, local cached composite PNGs. */
#include "nexus_ps1_art.h"
#include "psxcore_hash.h"
static int directory(const char *name)
{
    char path[1024];struct stat st;
    if(!state_path(path,name))return -1;
    if(lstat(path,&st))return errno==ENOENT?mkdir(path,0755):-1;
    return S_ISDIR(st.st_mode)?0:-1;
}
static unsigned artwork(struct nx_exfat *volume,const struct nx_ps1_catalog *catalog)
{
    static const char hex[]="0123456789abcdef";
    unsigned char *frame=NULL,*source=NULL,*composite=NULL,*old=NULL,hash[32];
    size_t frame_bytes=0,composite_bytes=0,old_bytes=0;unsigned i,j,done=0;NpSha256 state;
    if(read_state("frame.png",&frame,&frame_bytes,NX_PS1_PNG_MAX))return 0;
    np_sha256_init(&state);np_sha256_update(&state,frame,frame_bytes);np_sha256_final(&state,hash);
    for(j=0;j<32;j++)if(NX_PS1_FRAME_SHA256[2*j]!=hex[hash[j]>>4]||NX_PS1_FRAME_SHA256[2*j+1]!=hex[hash[j]&15])goto end;
    if(directory("art"))goto end;
    source=malloc(NX_PS1_PNG_MAX);if(!source)goto end;
    for(i=0;i<catalog->count;i++) {
        const struct nx_ps1_record *r=catalog->records+i;char folder[64],name[80],input[64];struct nx_exfat_file file,after;
        static const char *const formats[]={"ART/PSBBN/%s.png","ART/%s_COV.png"};
        const unsigned char *png=frame;size_t bytes=frame_bytes;unsigned k;
        snprintf(folder,sizeof(folder),"art/%016llx",(unsigned long long)r->id);
        snprintf(name,sizeof(name),"%s/jkt_001.png",folder);
        if(directory(folder))continue;
        for(k=0;r->state!=NX_MISSING&&r->serial[0]&&k<sizeof(formats)/sizeof(formats[0]);++k) {
            snprintf(input,sizeof(input),formats[k],r->serial);
            if(!nx_ps1_file_find(volume,input,&file)&&file.length<=NX_PS1_PNG_MAX&&file.length>=45&&
               !nx_exfat_read(volume,&file,0,source,(size_t)file.length)) {
                volume->cached_fat_sector=UINT32_MAX;
                if(!nx_ps1_file_find(volume,input,&after)&&after.cluster==file.cluster&&after.length==file.length&&
                   after.modified_token==file.modified_token&&after.contiguous==file.contiguous&&
                   !nx_ps1_frame_png(frame,frame_bytes,source,(size_t)file.length,&composite,&composite_bytes)) {
                    png=composite;bytes=composite_bytes;break;
                }
            }
        }
        if(!read_state(name,&old,&old_bytes,NX_PS1_PNG_MAX)) {
            if(old_bytes==bytes&&!memcmp(old,png,bytes)){free(old);old=NULL;free(composite);composite=NULL;done++;continue;}
            free(old);old=NULL;
        }
        if(!store(name,png,bytes))done++;
        free(composite);composite=NULL;
    }
end:free(old);free(composite);free(source);free(frame);return done;
}
