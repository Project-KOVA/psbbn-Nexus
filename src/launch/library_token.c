/* SPDX-License-Identifier: MIT */
#include "nexus_game_bootstrap.h"
#include "nexus_library.h"
#include "nexus_sonic_settings.h"
#include <string.h>
struct output { char *data; unsigned used; int bad; };
static void append(struct output *out, const char *text)
{
    while (*text) {
        if (out->used+1 >= NX_LIBRARY_TOKEN_BYTES) { out->bad=1; return; }
        out->data[out->used++]=*text++;
    }
    out->data[out->used]=0;
}
static void hex(struct output *out, uint64_t value)
{
    static const char digits[]="0123456789abcdef";
    char buffer[17]; unsigned count=0;
    do { buffer[count++]=digits[value&15]; value>>=4; } while(value);
    while(count) { char c[2]; c[0]=buffer[--count]; c[1]=0; append(out,c); }
    append(out,"|");
}
int nx_library_token(const struct nx_launch_request *r,const char *settings,char out[NX_LIBRARY_TOKEN_BYTES])
{
    struct output b; unsigned display,compatibility; size_t i;
    out[0]=0; b.data=out; b.used=0; b.bad=0;
    if(!r||r->version!=1||!r->record_id||!r->size||r->size%2048||
       !nx_relative_path(r->relative_path)||strchr(r->relative_path,'|')||
       strchr(r->relative_path,':')||strlen(r->game_id)!=11||
       !settings||strlen(settings)!=6||!nx_sonic_decode(settings[2],settings,&display,&compatibility)) return 0;
    for(i=0;i<11;i++) {
        char c=r->game_id[i];
        if(i<4?(c<'A'||c>'Z'):i==4?c!='_':i==8?c!='.':(c<'0'||c>'9'))return 0;
    }
    if(!nx_game_path_media(r->relative_path))return 0;
    if((r->record_id>=NX_LIBRARY_USB_ID)!=(r->volume.usb!=0)||
       (r->volume.usb&&settings[2]!='1'))return 0;
    append(&b,"NXL2|"); append(&b,settings); append(&b,"|"); append(&b,r->game_id); append(&b,"|");
    hex(&b,r->size); hex(&b,r->volume.serial); hex(&b,r->volume.exfat_offset);
    hex(&b,r->volume.volume_bytes); hex(&b,r->modified_token);
    if(r->volume.usb)append(&b,NX_LIBRARY_USB_TOKEN_PATH);
    append(&b,r->relative_path);
    if(b.bad){out[0]=0;return 0;} return 1;
}
int nx_library_uri(uint64_t id,char out[40])
{
    static const char prefix[]="pfs:/PP.NEXUS.L",digits[]="0123456789abcdef";
    unsigned i; if(!id)return 0;
    memcpy(out,prefix,sizeof(prefix)-1);
    for(i=0;i<16;i++)out[sizeof(prefix)-1+i]=digits[(id>>(60-4*i))&15];
    out[sizeof(prefix)-1+16]=0; return 1;
}
int nx_library_id(const char *uri,uint64_t *id)
{
    static const char prefix[]="pfs:/PP.NEXUS.L";
    unsigned i; uint64_t value=0;
    if(!uri||strlen(uri)!=sizeof(prefix)-1+16||memcmp(uri,prefix,sizeof(prefix)-1))return 0;
    for(i=sizeof(prefix)-1;uri[i];i++) {
        int c=nx_sonic_hex((unsigned char)uri[i]); if(c<0)return 0;
        value=(value<<4)|(unsigned)c;
    }
    if(!value)return 0;
    *id=value; return 1;
}
