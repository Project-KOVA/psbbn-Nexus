/* SPDX-License-Identifier: MIT. Bounded pointer-free IPC validation. */
#include "nexus_vmc_wire.h"
#include <string.h>
static nxv_u32 u32(const unsigned char *p) {
    return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);
}
int nxvw_decode_header(const unsigned char *p,size_t bytes,nxv_u64 expected,nxvw_frame *out) {
    nxv_u32 status;nxvw_frame f;
    if(!out)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    if(!p || bytes!=NXVW_HEADER_BYTES || !expected)return NXV_ARGUMENT;
    if(u32(p)!=NXVW_MAGIC || u32(p+4)!=NXVW_VERSION || u32(p+36))return NXV_CORRUPT;
    f.type=u32(p+8);f.session=u32(p+12)|((nxv_u64)u32(p+16)<<32);
    f.request=u32(p+20);f.index=u32(p+24);status=u32(p+28);f.payload_bytes=u32(p+32);
    f.status=status&0x80000000u?-(int)(~status)-1:(int)status;
    if(f.session!=expected)return NXV_STALE;
    if(f.payload_bytes>NXVW_MAX_PAYLOAD || f.type<NXVW_CARD || f.type>NXVW_CLOSED)return NXV_CORRUPT;
    if(f.type<=NXVW_READY) {
        if(f.request || f.status || f.index>=256)return NXV_CORRUPT;
        if(f.type!=NXVW_ROW && f.index)return NXV_CORRUPT;
        if(f.payload_bytes!=(f.type==NXVW_CARD?24u:f.type==NXVW_ROW?NXVW_SAVE_BYTES:0u))return NXV_CORRUPT;
    } else if(f.type==NXVW_INFO || f.type==NXVW_ICON) {
        if(!f.request || f.index>=256)return NXV_CORRUPT;
        if(f.type==NXVW_INFO && (f.status || f.payload_bytes!=NXVW_SAVE_BYTES))return NXV_CORRUPT;
        if(f.type==NXVW_ICON && ((f.status!=0 && f.status!=4) || f.payload_bytes<NXVW_ICON_PREFIX_BYTES))return NXV_CORRUPT;
    } else if(f.type==NXVW_ERROR) {
        if(f.payload_bytes || f.status>=0 || f.status<-9)return NXV_CORRUPT;
    } else if(!f.request || f.index || f.status || f.payload_bytes)return NXV_CORRUPT;
    *out=f;return NXV_OK;
}
int nxvw_validate_payload(const nxvw_frame *f,const void *data,size_t bytes) {
    const unsigned char *p=(const unsigned char *)data;unsigned int i;
    if(!f || (!data && bytes) || bytes!=f->payload_bytes || bytes>NXVW_MAX_PAYLOAD)return NXV_ARGUMENT;
    if(f->type==NXVW_CARD) {
        nxv_u32 capacity, free_limit, window;
        if(bytes!=24)return NXV_CORRUPT;
        capacity=u32(p);
        if(capacity==NXV_PS1_IMAGE_BYTES)
            return u32(p+4)==NXV_PS1_BLOCK_BYTES && u32(p+8)<=15 && u32(p+12)==u32(p+8) &&
                   u32(p+16)==15 && u32(p+20)<=15-u32(p+8)?NXV_OK:NXV_CORRUPT;
        if(capacity!=NXV_IMAGE_BYTES && capacity!=NXV_IMAGE64_BYTES)return NXV_CORRUPT;
        free_limit=capacity==NXV_IMAGE_BYTES?8135u:65255u;
        window=capacity/1024/1000*1000+1;
        if(u32(p+4)!=1024 || u32(p+8)>free_limit || u32(p+16)!=window ||
           u32(p+12)>window || u32(p+12)>u32(p+8) || u32(p+20)>256)return NXV_CORRUPT;
    } else if(f->type==NXVW_ROW || f->type==NXVW_INFO) {
        if(bytes!=NXVW_SAVE_BYTES || !p[0] || p[32] || p[33] || p[34] || p[35] ||
           (u32(p+36)&0x8030u)!=0x8020u || u32(p+60)>4096 || u32(p+64)>NXV_IMAGE64_BYTES ||
           u32(p+68)>NXV_MAX_CLUSTERS || u32(p+72)<2 || u32(p+72)>512)return NXV_CORRUPT;
        for(i=0;i<32 && p[i];i++)if(p[i]=='/' || p[i]=='\\')return NXV_CORRUPT;
    } else if(f->type==NXVW_ICON) {
        nxv_u32 model,decoded,tex,sys,reason;
        if(bytes<128 || p[64] || p[65] || p[66] || p[67] || p[120] || p[121] || p[122] || p[123])return NXV_CORRUPT;
        model=u32(p+76);decoded=u32(p+80);tex=u32(p+84);sys=u32(p+124);reason=u32(p+72);
        if(u32(p+68)>64 || model>196608 || decoded>140400 || (tex && tex!=32768) ||
           (sys && sys!=964) || bytes!=128u+sys+model)return NXV_CORRUPT;
        if(f->status==4) {
            if(model || decoded || tex || reason<1 || reason>6)return NXV_CORRUPT;
        } else {
            if(f->status || reason || model<40 || !decoded || sys!=964 || !p[88] ||
               u32(p+128+sys)!=0x10000u || (u32(p+128+sys+8)&~7u))return NXV_CORRUPT;
        }
        if(sys && memcmp(p+128,"PS2D",4))return NXV_CORRUPT;
    } else if(bytes || (f->type!=NXVW_READY && f->type!=NXVW_ERROR && f->type!=NXVW_CLOSED))return NXV_CORRUPT;
    return NXV_OK;
}
