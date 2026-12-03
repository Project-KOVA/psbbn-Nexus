/* SPDX-License-Identifier: MIT */
#include "activity.h"
#include <string.h>

/* The private preview requests HTTP/1.0 with connection close and an exact
 * single-edition text response. Never commit a partial or unknown count. */
int activity_parse(const char *response, PlayerReport *out)
{
    const char *body=strstr(response,"\r\n\r\n");
    if (!body || (strncmp(response,"HTTP/1.0 200 ",13) && strncmp(response,"HTTP/1.1 200 ",13))) return 0;
    const char prefix[]="N1 sandstorm SLUS_207.44 ";
    body+=4;
    if (strncmp(body,prefix,sizeof(prefix)-1)) return 0;
    body+=sizeof(prefix)-1;
    int count=0, digits=0;
    while (*body>='0' && *body<='9') {
        if (++digits>6) return 0;
        count=count*10+(*body++-'0');
    }
    if (!digits || *body++!=' ' || strlen(body)!=25 || body[24]!='\n') return 0;
    const char pattern[]="0000-00-00T00:00:00.000Z";
    for (int i=0;i<24;++i)
        if (pattern[i]=='0' ? (body[i]<'0' || body[i]>'9') : body[i]!=pattern[i]) return 0;
    memcpy(out->time,body,24);
    out->time[24]=0;
    out->players=count;
    return 1;
}
