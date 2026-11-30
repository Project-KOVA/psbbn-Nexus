/* SPDX-License-Identifier: MIT */
#include "nexus_library_policy.h"
#include "nexus_sonic_settings.h"
#include <string.h>
static int id_valid(const char *id)
{
    unsigned i;
    for(i=0;i<11;i++) {
        char c=id[i];
        if(i<4?(c<'A'||c>'Z'):i==4?c!='_':i==8?c!='.':(c<'0'||c>'9'))return 0;
    }
    return 1;
}
int nx_library_policy_valid(const char *data,size_t size)
{
    size_t at,prior,line;int version;
    if(!data||size<6||size>=8192||memcmp(data,"NXLP",4)||data[5]!='\n')return 0;
    version=data[4]-'0';if(version!=1&&version!=2)return 0;
    line=version==1?12:14;
    if((size-6)%line)return 0;
    for(at=6;at<size;at+=line) {
        const char *id=data+at+(version==2?2:0);
        if((version==2&&((data[at]!='N'&&data[at]!='O'&&data[at]!='B')||data[at+1]!='|'))||
           !id_valid(id)||data[at+line-1]!='\n')return 0;
        for(prior=6;prior<at;prior+=line)
            if(!memcmp(data+prior+(version==2?2:0),id,11))return 0;
    }
    return 1;
}
unsigned nx_library_policy_cores(const char *data,const char *id)
{
    const char *p;unsigned line,skip;
    if(!data||!id||strlen(id)!=11||!id_valid(id))return 0;
    line=data[4]=='1'?12:14;skip=line==12?0:2;
    for(p=data+6;*p;p+=line)if(!memcmp(p+skip,id,11)) {
        if(line==12||*p=='B')return 0;
        return *p=='N'?NX_CORE_OPL:NX_CORE_NEUTRINO;
    }
    return NX_CORE_BOTH;
}
int nx_library_policy_settings(const char *data,const char *id,const char *settings)
{
    unsigned display,compatibility,core;
    if(!settings||strlen(settings)!=6||!nx_sonic_decode(settings[2],settings,&display,&compatibility))return 0;
    core=settings[2]=='2'||settings[2]=='4'?NX_CORE_OPL:NX_CORE_NEUTRINO;
    return (nx_library_policy_cores(data,id)&core)!=0;
}
