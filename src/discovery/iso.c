/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT
 * Bounded ISO9660 root/SYSTEM.CNF metadata reader, not a game compatibility check.
 * Layout reference: ECMA-119, primary volume descriptor and directory records.
 */
#include "nexus_catalog.h"
#include <string.h>
#include <ctype.h>

#define SECTOR 2048u
#define ROOT_LIMIT (1024u * 1024u)
#define CNF_LIMIT 65536u
static uint32_t le32(const unsigned char *p)
{ return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
static uint32_t be32(const unsigned char *p)
{ return p[3] | (uint32_t)p[2]<<8 | (uint32_t)p[1]<<16 | (uint32_t)p[0]<<24; }
static int both32(const unsigned char *p, uint32_t *value)
{ *value=le32(p); return *value==be32(p+4); }
static int fetch(const struct nx_reader *r, struct nx_iso_info *info,
                 uint64_t at, void *buffer, size_t size)
{
    if (at>r->size || size>r->size-at) return NX_ISO_MALFORMED;
    if (r->read_at(r->context,at,buffer,size)) return NX_ISO_IO;
    info->bytes_read+=size;
    return NX_ISO_OK;
}
static int ascii_equal(const unsigned char *p, size_t n, const char *s)
{
    size_t i;
    if (n!=strlen(s)) return 0;
    for (i=0;i<n;i++) if (toupper(p[i])!=s[i]) return 0;
    return 1;
}
static int boot_config(unsigned char *text, size_t size, struct nx_iso_info *info)
{
    size_t at=0;
    int found=0;
    /* Embedded NULs are not accepted as an alternative hidden configuration. */
    if (memchr(text,0,size)) return NX_ISO_MALFORMED;
    while (at<size) {
        size_t start=at,end,key,value,stop,i,base;
        while (at<size && text[at]!='\n' && text[at]!='\r') at++;
        end=at;
        while (at<size && (text[at]=='\n' || text[at]=='\r')) at++;
        while (start<end && (text[start]==' ' || text[start]=='\t')) start++;
        key=start;
        while (start<end && text[start]!='=' && text[start]!=' ' && text[start]!='\t') start++;
        if (!ascii_equal(text+key,start-key,"BOOT2")) continue;
        while (start<end && (text[start]==' ' || text[start]=='\t')) start++;
        if (start==end || text[start++]!='=') return NX_ISO_MALFORMED;
        while (start<end && (text[start]==' ' || text[start]=='\t')) start++;
        value=start;stop=end;
        while (stop>value && (text[stop-1]==' ' || text[stop-1]=='\t')) stop--;
        if (found++ || stop-value<8 || stop-value>=NX_BOOT_BYTES) return NX_ISO_MALFORMED;
        if (!ascii_equal(text+value,7,"CDROM0:")) return NX_ISO_UNKNOWN;
        memcpy(info->boot_path,text+value,stop-value);
        info->boot_path[stop-value]=0;
        for (i=value;i<stop;i++) if (text[i]<32 || text[i]>126) return NX_ISO_UNKNOWN;
        base=value+7;
        for (i=base;i<stop;i++) if (text[i]=='\\' || text[i]=='/') base=i+1;
        i=base;
        if (stop-i<11) return NX_ISO_UNKNOWN;
        for (;i<base+4;i++) if (!isalpha(text[i])) return NX_ISO_UNKNOWN;
        if (text[i++]!='_') return NX_ISO_UNKNOWN;
        for (;i<base+8;i++) if (!isdigit(text[i])) return NX_ISO_UNKNOWN;
        if (text[i++]!='.') return NX_ISO_UNKNOWN;
        for (;i<base+11;i++) if (!isdigit(text[i])) return NX_ISO_UNKNOWN;
        if (i!=stop && !(stop-i==2 && text[i]==';' && text[i+1]=='1')) return NX_ISO_UNKNOWN;
        for (i=0;i<11;i++) info->game_id[i]=(char)toupper(text[base+i]);
        info->game_id[11]=0;
    }
    return found ? NX_ISO_OK : NX_ISO_UNKNOWN;
}
int nx_iso_probe(const struct nx_reader *r, struct nx_iso_info *info)
{
    unsigned char block[SECTOR],cnf[CNF_LIMIT];
    uint32_t root_lba=0,root_bytes=0,volume=0,cnf_lba=0,cnf_bytes=0;
    unsigned descriptor,offset;
    int primary=0,terminated=0,cnf_found=0,result;
    memset(info,0,sizeof(*info));
    if (!r || !r->read_at || r->size<18u*SECTOR) return NX_ISO_MALFORMED;
    for (descriptor=16;descriptor<48;descriptor++) {
        result=fetch(r,info,(uint64_t)descriptor*SECTOR,block,sizeof(block));
        if (result) return result;
        if (memcmp(block+1,"CD001",5) || block[6]!=1) return NX_ISO_UNKNOWN;
        if (block[0]==255) { terminated=1;break; }
        if (block[0]!=1) continue;
        if (primary++) return NX_ISO_MALFORMED;
        if (!both32(block+80,&volume) || !volume || (uint64_t)volume*SECTOR>r->size ||
            block[128]!=0 || block[129]!=8 || block[130]!=8 || block[131]!=0 ||
            block[156]<34 || block[157] || !(block[181]&2) ||
            !both32(block+158,&root_lba) || !both32(block+166,&root_bytes)) return NX_ISO_MALFORMED;
    }
    if (!primary || !terminated || !root_bytes || root_bytes>ROOT_LIMIT ||
        root_lba>=volume || root_bytes>(uint64_t)(volume-root_lba)*SECTOR) return NX_ISO_MALFORMED;
    for (offset=0;offset<root_bytes;offset+=SECTOR) {
        size_t available=root_bytes-offset<SECTOR?root_bytes-offset:SECTOR,pos=0;
        result=fetch(r,info,(uint64_t)root_lba*SECTOR+offset,block,available);
        if (result) return result;
        while (pos<available && block[pos]) {
            const unsigned char *entry=block+pos;
            size_t length=entry[0],name_length;
            uint32_t extent,bytes;
            if (length<34 || length>available-pos) return NX_ISO_MALFORMED;
            name_length=entry[32];
            if (!name_length || name_length>length-33 || entry[1] ||
                !both32(entry+2,&extent) || !both32(entry+10,&bytes) ||
                extent>=volume || bytes>(uint64_t)(volume-extent)*SECTOR) return NX_ISO_MALFORMED;
            if (ascii_equal(entry+33,name_length,"SYSTEM.CNF;1") || ascii_equal(entry+33,name_length,"SYSTEM.CNF")) {
                if (cnf_found++ || (entry[25]&0x82) || entry[26] || entry[27] || !bytes || bytes>CNF_LIMIT)
                    return NX_ISO_MALFORMED;
                cnf_lba=extent;cnf_bytes=bytes;
            }
            pos+=length;
        }
    }
    if (!cnf_found) return NX_ISO_UNKNOWN;
    result=fetch(r,info,(uint64_t)cnf_lba*SECTOR,cnf,cnf_bytes);
    return result ? result : boot_config(cnf,cnf_bytes,info);
}
