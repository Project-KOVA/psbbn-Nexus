/* SPDX-License-Identifier: MIT. Typed registry, stock fields/properties/cache view. */
#include "nexus_vmc_browse.h"
#include <string.h>
#define NONE 0xffffffffu
typedef struct {nxv_u32 serial,index,request;int active,kind,state,canceled;unsigned char row[76];nxvg_property property;} job;
struct nxvg_view {
    nxvc_client *client;nxv_u64 session,owner,last_owner;nxv_u32 serial,current;
    nxvg_codec codec;void *codec_context;int active,draining;
    unsigned char selected[256];job jobs[4];
};
typedef char nxvg_fits[(sizeof(nxvg_view)<=NXVG_WORKSPACE)?1:-1];
static nxv_u32 u32(const unsigned char *p){return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);}
static int valid_utf8(const unsigned char *s,unsigned int n) {
    unsigned int at=0;
    while(at<n) {
        unsigned int c=s[at++],more,min,value;
        if(c<128){if(c<32 || c==127)return 0;continue;}
        if(c>=0xc2 && c<=0xdf){more=1;min=0x80;value=c&31;}
        else if(c>=0xe0 && c<=0xef){more=2;min=0x800;value=c&15;}
        else if(c>=0xf0 && c<=0xf4){more=3;min=0x10000;value=c&7;}
        else return 0;
        while(more--){if(at>=n || (s[at]&0xc0)!=0x80)return 0;value=(value<<6)|(s[at++]&63);}
        if(value<min || value>0x10ffff || (value>=0xd800 && value<=0xdfff))return 0;
    }
    return 1;
}
static int convert(nxvg_view *v,const unsigned char *s,unsigned int n,char *out) {
    int bytes;memset(out,0,256);
    bytes=v->codec(v->codec_context,s,n,out,256);
    if(bytes<0 || bytes>=256 || out[bytes] || !valid_utf8((const unsigned char *)out,(unsigned int)bytes))return NXV_CORRUPT;
    return NXV_OK;
}
static int check(nxvg_view *v,nxv_u64 session,nxv_u64 owner) {
    nxv_info info;
    if(!v || !v->active || v->session!=session || v->owner!=owner)return NXV_STALE;
    return nxvc_card(v->client,session,&info);
}
nxvg_view *nxvg_init(nxvg_workspace *work) {
    nxvg_view *v;if(!work)return 0;v=(nxvg_view *)work;memset(v,0,sizeof(*v));v->current=NONE;return v;
}
size_t nxvg_workspace_bytes(void){return sizeof(nxvg_view);}
int nxvg_bind(nxvg_view *v,nxvc_client *client,nxv_u64 session,nxv_u64 owner,nxvg_codec codec,void *context) {
    nxv_info info;int r;
    if(!v || !client || !codec || !session || !owner || owner<=v->last_owner)return NXV_ARGUMENT;
    if(v->active || v->draining)return NXV_LIMIT;
    r=nxvc_card(client,session,&info);if(r!=NXV_OK)return r;
    v->client=client;v->session=session;v->owner=owner;v->last_owner=owner;v->codec=codec;v->codec_context=context;
    v->active=1;v->current=NONE;memset(v->jobs,0,sizeof(v->jobs));memset(v->selected,0,sizeof(v->selected));return NXV_OK;
}
static job *find(nxvg_view *v,nxvg_job_ref ref) {
    job *j;if(!v || !v->active || ref.session!=v->session || ref.owner!=v->owner || ref.slot>=4)return 0;
    j=&v->jobs[ref.slot];return j->active && j->serial==ref.serial?j:0;
}
void nxvg_retire(nxvg_view *v,nxv_u64 session,nxv_u64 owner) {
    if(!v || !v->active || session!=v->session || owner!=v->owner)return;
    v->active=0;v->draining=1;v->current=NONE;memset(v->jobs,0,sizeof(v->jobs));nxvc_retire(v->client,session);
}
int nxvg_drained(nxvg_view *v){return v && !v->active && !v->draining;}
static void locator(nxv_u64 tag,nxv_u32 index,char *out) {
    unsigned int i;const char *digits="0123456789abcdef";memcpy(out,"nexus-vmc:",10);
    for(i=0;i<16;i++)out[10+i]=digits[(unsigned int)(tag>>((15-i)*4))&15];
    out[26]='/';for(i=0;i<8;i++)out[27+i]=digits[(index>>((7-i)*4))&15];out[35]=0;
}
int nxvg_field(nxvg_view *v,nxv_u64 session,nxv_u64 owner,nxv_u32 index,unsigned int field,nxvg_value *out) {
    unsigned char row[76];unsigned int n;int r;
    if(!out)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    r=check(v,session,owner);if(r!=NXV_OK)return r;
    if(field>8)return NXV_ARGUMENT;
    r=nxvc_save(v->client,session,index,row);if(r!=NXV_OK)return r;
    switch(field) {
    case 0:out->number=v->selected[index];break;
    case 1:
        out->is_text=1;for(n=0;n<32 && row[n];n++);
        if(convert(v,row,n,out->text)!=NXV_OK)memcpy(out->text,"Save",5);
        break;
    case 2:out->is_text=1;locator(session,index,out->text);break;
    case 3:out->number=0;break;
    case 4:out->number=3;break; /* stock save-folder entry type */
    case 5:out->number=4;break; /* PS2 card type */
    case 6:out->number=0;break; /* stock MC list leaves stat.st_mode zero */
    case 7:out->number=u32(row+36);break; /* stock MC attr is AttrFile */
    case 8:out->number=0;break;
    }
    return NXV_OK;
}
int nxvg_select(nxvg_view *v,nxv_u64 session,nxv_u64 owner,nxv_u32 index,int selected) {
    unsigned char row[76];int r=check(v,session,owner);if(r!=NXV_OK)return r;
    if(selected!=0 && selected!=1)return NXV_ARGUMENT;
    r=nxvc_save(v->client,session,index,row);if(r!=NXV_OK)return r;
    v->selected[index]=(unsigned char)selected;return NXV_OK;
}
int nxvg_static_field(const char *label,const char *url,unsigned int field,nxvg_value *out) {
    unsigned int n;const char *s;
    if(!label || !url || !out || field>8)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    if(field==1 || field==2) {
        s=field==1?label:url;for(n=0;n<256 && s[n];n++);
        if(n==256 || !valid_utf8((const unsigned char *)s,n))return NXV_ARGUMENT;
        memcpy(out->text,s,n+1);out->is_text=1;
    } else if(field==4)out->number=3;
    else if(field==6)out->number=0x4000u|0755u;
    return NXV_OK;
}
static int hex(char c){return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:-1;}
static int hex8(const char *s,nxv_u32 *out) {
    unsigned int i;nxv_u32 n=0;int h;
    for(i=0;i<8;i++){h=hex(s[i]);if(h<0)return 0;n=(n<<4)|(unsigned int)h;}
    *out=n;return 1;
}
int nxvg_route(const char *s,int mutation,nxvg_location *out) {
    unsigned int i;int h;nxvg_location found;
    if(!s || !out)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    memset(&found,0,sizeof(found));
    for(i=0;i<10;i++){char c=s[i];if(c>='A' && c<='Z')c=(char)(c-'A'+'a');if(c!="nexus-vmc:"[i])return 3;}
    if(mutation)return -9;
    if(memcmp(s,"nexus-vmc:",10))return NXV_ARGUMENT;
    if(!strcmp(s+10,"cards")){out->kind=NXVG_CARDS;return NXV_OK;}
    if(!strncmp(s+10,"card/",5)) {
        if(!hex8(s+15,&found.index) || s[23])return NXV_ARGUMENT;
        found.kind=NXVG_CARD;*out=found;return NXV_OK;
    }
    for(i=0;i<16;i++){h=hex(s[10+i]);if(h<0)return NXV_ARGUMENT;found.session=(found.session<<4)|(unsigned int)h;}
    if(s[26]!='/' || !hex8(s+27,&found.index) || s[35] || !found.session || found.index>=256)return NXV_ARGUMENT;
    found.kind=NXVG_SAVE;*out=found;return NXV_OK;
}
int nxvg_start(nxvg_view *v,nxv_u64 session,nxv_u64 owner,nxv_u32 index,int kind,nxvg_job_ref *out) {
    unsigned int i;unsigned char row[76];int r;
    if(!out)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));r=check(v,session,owner);if(r!=NXV_OK)return r;
    if(kind!=NXVG_INFO && kind!=NXVG_ICON)return NXV_ARGUMENT;
    r=nxvc_save(v->client,session,index,row);if(r!=NXV_OK)return r;
    for(i=0;i<4;i++)if(!v->jobs[i].active)break;
    if(i==4 || v->serial==0xffffffffu)return NXV_LIMIT;
    memset(&v->jobs[i],0,sizeof(v->jobs[i]));v->jobs[i].serial=++v->serial;v->jobs[i].index=index;
    v->jobs[i].active=1;v->jobs[i].kind=kind;v->jobs[i].state=1;memcpy(v->jobs[i].row,row,76);
    out->session=session;out->owner=owner;out->slot=i;out->serial=v->serial;return NXV_OK;
}
static int property(nxvg_view *v,job *j,const unsigned char *p,int status) {
    nxvg_property *out=&j->property;unsigned int n,split=u32(p+68);
    memset(out,0,sizeof(*out));for(n=0;n<32 && j->row[n];n++);
    if(convert(v,j->row,n,out->directory)!=NXV_OK)memcpy(out->directory,"Save",5);
    for(n=0;n<64 && p[n];n++);
    if(split>n)return NXV_CORRUPT;
    if(convert(v,p,n,out->title)!=NXV_OK || convert(v,p,split?split:n,out->line1)!=NXV_OK ||
       (split && convert(v,p+split,n-split,out->line2)!=NXV_OK))return NXV_CORRUPT;
    if(!n){memcpy(out->title,out->directory,256);memcpy(out->line1,out->directory,256);}
    out->mode=u32(j->row+36);out->attributes=u32(j->row+40);out->file_count=u32(j->row+60);
    out->logical_bytes=u32(j->row+64);out->allocated_clusters=u32(j->row+68);
    memcpy(out->created,j->row+44,8);memcpy(out->modified,j->row+52,8);out->icon_reason=status==4?u32(p+72):0;
    return NXV_OK;
}
int nxvg_tick(nxvg_view *v,unsigned int units) {
    unsigned int i,best=4;int r,status,exit_status,state;nxv_info info;
    if(!v || !v->client || !units || units>8)return NXV_ARGUMENT;
    if(!v->active && !v->draining)return NXV_STALE;
    r=nxvc_poll(v->client,units);state=nxvc_state(v->client,&status,&exit_status);
    if(!v->active){if(state==NXVC_CLOSED)v->draining=0;return v->draining?NXV_MORE:NXV_CANCELED;}
    if(state==NXVC_RETIRING || state==NXVC_CLOSED){nxvg_retire(v,v->session,v->owner);if(state==NXVC_CLOSED)v->draining=0;return status;}
    if(r!=NXV_OK)return r;
    r=nxvc_card(v->client,v->session,&info);if(r!=NXV_OK)return r;
    if(v->current!=NONE) {
        job *j=&v->jobs[v->current];
        if(j->state==2 && state==NXVC_RESULT) {
            nxvw_frame frame;const unsigned char *payload;
            r=nxvc_result(v->client,v->session,&frame,&payload);if(r!=NXV_OK)return r;
            if(frame.request!=j->request || frame.index!=j->index || frame.type!=NXVW_ICON){nxvg_retire(v,v->session,v->owner);return NXV_CORRUPT;}
            r=property(v,j,payload,frame.status);
            if(j->canceled || r!=NXV_OK || j->kind==NXVG_INFO) {
                nxvc_consume(v->client,v->session,j->request);v->current=NONE;state=NXVC_IDLE;
                if(j->canceled)j->active=0;
                else {j->state=r==NXV_OK?3:4;}
            } else j->state=3;
        }
    }
    if(v->current==NONE && state==NXVC_IDLE) {
        for(i=0;i<4;i++)if(v->jobs[i].active && v->jobs[i].state==1 && (best==4 || v->jobs[i].serial<v->jobs[best].serial))best=i;
        if(best<4) {
            job *j=&v->jobs[best];r=nxvc_request(v->client,v->session,NXVW_GET_ICON,j->index,&j->request);
            if(r!=NXV_MORE)return r;
            j->state=2;v->current=best;
        }
    }
    return NXV_OK;
}
int nxvg_info(nxvg_view *v,nxvg_job_ref ref,nxvg_property *out) {
    job *j;int r;if(!out)return NXV_ARGUMENT;memset(out,0,sizeof(*out));
    j=find(v,ref);if(!j)return NXV_STALE;if(j->canceled)return NXV_CANCELED;
    r=check(v,ref.session,ref.owner);if(r!=NXV_OK)return r;
    if(j->state==4)return NXV_CORRUPT;
    if(j->state!=3)return NXV_NOT_READY;
    *out=j->property;return NXV_OK;
}
int nxvg_cache(nxvg_view *v,nxvg_job_ref ref,const unsigned char **bytes,nxv_u32 *length,nxvg_property *out) {
    job *j;nxvw_frame frame;const unsigned char *payload;int r;
    if(!bytes || !length || !out)return NXV_ARGUMENT;
    *bytes=0;*length=0;
    r=nxvg_info(v,ref,out);if(r!=NXV_OK)return r;j=find(v,ref);if(j->kind!=NXVG_ICON){memset(out,0,sizeof(*out));return NXV_ARGUMENT;}
    r=nxvc_result(v->client,v->session,&frame,&payload);if(r!=NXV_OK){memset(out,0,sizeof(*out));return r;}
    if(frame.request!=j->request || frame.index!=j->index){memset(out,0,sizeof(*out));return NXV_STALE;}
    if(frame.status==4)return 4;
    *bytes=payload+128;*length=u32(payload+124)+u32(payload+76);return NXV_OK;
}
int nxvg_consume(nxvg_view *v,nxvg_job_ref ref) {
    job *j=find(v,ref);int r;
    if(!j)return NXV_STALE;
    r=check(v,ref.session,ref.owner);if(r!=NXV_OK)return r;
    if(j->state!=3 && j->state!=4)return NXV_NOT_READY;
    if(j->kind==NXVG_ICON && v->current==ref.slot){r=nxvc_consume(v->client,v->session,j->request);if(r!=NXV_OK)return r;v->current=NONE;}
    j->active=0;return NXV_OK;
}
int nxvg_cancel(nxvg_view *v,nxvg_job_ref ref) {
    job *j=find(v,ref);if(!j)return NXV_STALE;
    if(j->state==2){j->canceled=1;return NXV_OK;}
    if(j->kind==NXVG_ICON && v->current==ref.slot){nxvc_consume(v->client,v->session,j->request);v->current=NONE;}
    j->active=0;return NXV_OK;
}
