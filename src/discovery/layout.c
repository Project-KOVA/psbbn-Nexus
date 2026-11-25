/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Read-only APA-Jail A2/MBR contract validator. No formatting or device writes.
 * Geometry lead: Berion's APA-Jail as used by the pinned Definitive installer.
 */
#include "nexus_layout.h"
#include <string.h>

#define APA_LIMIT 128u
static uint32_t le32(const unsigned char *p)
{return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const unsigned char *p){return le32(p)|(uint64_t)le32(p+4)<<32;}
static int read_header(const struct nx_reader *disk,uint32_t lba,uint64_t limit,unsigned char *header)
{
    uint64_t at=(uint64_t)lba*512;uint32_t sum=0;unsigned i;
    if(at>limit||1024>limit-at||at>disk->size||1024>disk->size-at)return NX_LAYOUT_BAD;
    if(disk->read_at(disk->context,at,header,1024))return NX_LAYOUT_IO;
    if(memcmp(header+4,"APA\0",4)||le32(header+64)!=lba)return NX_LAYOUT_BAD;
    for(i=4;i<1024;i+=4)sum+=le32(header+i);
    if(sum!=le32(header))return NX_LAYOUT_BAD;
    return NX_LAYOUT_OK;
}
int nx_hybrid_layout(const struct nx_reader *disk,struct nx_hybrid_layout *layout)
{
    unsigned char root[1024],header[1024],sub[1024],boot[512];
    uint64_t start[3],length[3],end[3],seen_start[APA_LIMIT],seen_end[APA_LIMIT];
    uint32_t current=0,previous=0,root_previous;unsigned count=0,i,j;int result;
    if(!layout)return NX_LAYOUT_BAD;
    memset(layout,0,sizeof(*layout));
    if(!disk||!disk->read_at||disk->size<1024||disk->size%512)return NX_LAYOUT_BAD;
    result=read_header(disk,0,disk->size,root);if(result)return result;
    if(memcmp(root+16,"__mbr\0",6)||memcmp(root+224,"APAJ-A2\0",8)||root[510]!=0x55||root[511]!=0xaa)return NX_LAYOUT_BAD;
    for(i=0;i<3;i++) {
        const unsigned char *p=root+446+i*16;
        if((p[0]!=0&&p[0]!=0x80)||p[4]!=(i==2?7:0x17))return NX_LAYOUT_BAD;
        start[i]=(uint64_t)le32(p+8)*512;length[i]=(uint64_t)le32(p+12)*512;
        if(!start[i]||!length[i]||start[i]>disk->size||length[i]>disk->size-start[i])return NX_LAYOUT_BAD;
        end[i]=start[i]+length[i];
    }
    for(i=494;i<510;i++)if(root[i])return NX_LAYOUT_BAD;
    if(start[0]<1024||end[0]>start[1]||end[1]>start[2]||length[1]!=32u*1024u*1024u)return NX_LAYOUT_BAD;
    root_previous=le32(root+12);
    do {
        uint32_t sectors,subs,flags;uint64_t at,finish;
        if(count==APA_LIMIT)return NX_LAYOUT_LIMIT;
        result=read_header(disk,current,end[0],header);if(result)return result;
        sectors=le32(header+68);subs=le32(header+76);flags=(unsigned)header[74]|(unsigned)header[75]<<8;
        at=(uint64_t)current*512;finish=at+(uint64_t)sectors*512;
        if(sectors<262144u||(sectors&(sectors-1))||current%sectors||finish>end[0]||subs>64||
           (count&&le32(header+12)!=previous)||(flags&1u&&subs))return NX_LAYOUT_BAD;
        for(i=0;i<count;i++)if(at<seen_end[i]&&seen_start[i]<finish)return NX_LAYOUT_BAD;
        seen_start[count]=at;seen_end[count]=finish;
        for(i=0;i<subs;i++) {
            uint32_t lba=le32(header+512+i*8),size=le32(header+516+i*8);
            result=read_header(disk,lba,end[0],sub);if(result)return result;
            if(le32(sub+68)!=size||!(sub[74]&1)||le32(sub+88)!=current||le32(sub+76)||
               (uint64_t)lba*512+(uint64_t)size*512>end[0])return NX_LAYOUT_BAD;
            for(j=0;j<i;j++)if(le32(header+512+j*8)==lba)return NX_LAYOUT_BAD;
        }
        previous=current;current=le32(header+8);count++;
    }while(current);
    if(root_previous&&root_previous!=previous)return NX_LAYOUT_BAD;
    /* Every referenced subpartition must also be present in the checked chain;
     * every linked subpartition must point back to a main that names it. */
    for(i=0;i<count;i++) {
        uint32_t lba=(uint32_t)(seen_start[i]/512),main_lba;unsigned found=0;
        result=read_header(disk,lba,end[0],header);if(result)return result;
        if(header[74]&1) {
            main_lba=le32(header+88);result=read_header(disk,main_lba,end[0],sub);if(result)return result;
            if(sub[74]&1||le32(sub+76)>64)return NX_LAYOUT_BAD;
            for(j=0;j<le32(sub+76);j++)if(le32(sub+512+j*8)==lba&&le32(sub+516+j*8)==le32(header+68))found++;
            if(found!=1)return NX_LAYOUT_BAD;
        }else for(j=0;j<le32(header+76);j++) {
            unsigned k;found=0;
            for(k=0;k<count;k++)if(seen_start[k]/512==le32(header+512+j*8))found++;
            if(found!=1)return NX_LAYOUT_BAD;
        }
    }
    if(disk->read_at(disk->context,start[2],boot,sizeof(boot)))return NX_LAYOUT_IO;
    if(memcmp(boot+3,"EXFAT   ",8)||boot[108]!=9||le64(boot+64)!=start[2]/512||
       le64(boot+72)>length[2]/512)return NX_LAYOUT_BAD;
    layout->apa_end=end[0];layout->recovery_offset=start[1];layout->recovery_length=length[1];
    layout->exfat_offset=start[2];layout->exfat_length=length[2];layout->apa_headers=count;return NX_LAYOUT_OK;
}
