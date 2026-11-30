/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* SPDX-License-Identifier: MIT */
#include "nexus_old_linux.h"
extern long nx_raw_fstat64(int descriptor,void *buffer);
int nx_linux_fstat64_metadata(int descriptor,struct nx_linux_metadata *metadata)
{
    union { unsigned int words[26];unsigned long long alignment; } raw;
    long result;
    typedef char word_is_32_bits[sizeof(unsigned int)==4?1:-1];
    typedef char pointer_is_o32[sizeof(void *)==4?1:-1];
    (void)sizeof(word_is_32_bits);(void)sizeof(pointer_is_o32);
    result=nx_raw_fstat64(descriptor,raw.words);
    if(result<0)return (int)result;
    metadata->size=(unsigned long long)raw.words[14]|((unsigned long long)raw.words[15]<<32);
    metadata->inode=(unsigned long long)raw.words[4]|((unsigned long long)raw.words[5]<<32);
    metadata->device=raw.words[0];metadata->mode=raw.words[6];
    metadata->rdevice=raw.words[10];
    metadata->mtime=raw.words[18];metadata->ctime=raw.words[20];
    return 0;
}
int nx_linux_fstat64_size(int descriptor,unsigned long long *size)
{
    struct nx_linux_metadata metadata;int result;
    result=nx_linux_fstat64_metadata(descriptor,&metadata);
    if(!result)*size=metadata.size;
    return result;
}
