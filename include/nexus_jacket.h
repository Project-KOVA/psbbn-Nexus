/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_JACKET_H
#define NEXUS_JACKET_H

#define NX_JACKET_CACHE "/opt0/bn/nexus/jackets"
#define NX_JACKET_WORKER "/opt0/bn/nexus/refresh-jackets"

/* The boot ID and stock catalog spell the same serial differently. */
static inline int nx_jacket_id(const char *id,char *key)
{
    unsigned i;
    for(i=0;i<4;i++) {
        unsigned c=(unsigned char)id[i];
        if(c>='a'&&c<='z')c-=32;
        if(c<'A'||c>'Z')return 0;
        key[i]=(char)c;
    }
    if(id[4]!='_'&&id[4]!='-')return 0;
    key[4]='_';
    for(i=5;i<8;i++) {
        if(id[i]<'0'||id[i]>'9')return 0;
        key[i]=id[i];
    }
    if(id[8]=='.')id++;
    key[8]='.';
    for(i=8;i<10;i++) {
        if(id[i]<'0'||id[i]>'9')return 0;
        key[i+1]=id[i];
    }
    if(id[10])return 0;
    key[11]=0;
    return 1;
}
#endif
