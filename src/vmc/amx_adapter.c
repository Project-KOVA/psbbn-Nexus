/* SPDX-License-Identifier: MIT. No stock object/pointer impersonation. */
#include "nexus_vmc_amx.h"
#include <string.h>
typedef char nxva_cell32[(sizeof(nxva_cell)==4)?1:-1];
static int fail(const nxva_ops *ops,void *amx,int error) {
    ops->raise(ops->context,amx,error);return -1;
}
static int bounds(const nxva_ops *ops,void *amx,nxva_bounds *b) {
    if(ops->snapshot(ops->context,amx,b)!=NXV_OK)return 0;
    return !(b->heap&3) && !(b->stack&3) && !(b->top&3) &&
        b->heap<=b->stack && b->stack<=b->top && b->top<=b->extent && b->top<=0x7fffffffu;
}
static int span(const nxva_ops *ops,void *amx,const nxva_bounds *b,nxva_cell offset,
                nxv_u32 cells,nxva_cell **out) {
    nxv_u32 at=(nxv_u32)offset,bytes;
    *out=0;if(offset<0 || (at&3) || !cells || cells>0x1fffffffu)return 0;
    bytes=cells*4;
    if(!((at<b->heap && bytes<=b->heap-at) || (at>=b->stack && at<b->top && bytes<=b->top-at)))return 0;
    return ops->address(ops->context,amx,at,out)==NXV_OK && *out!=0;
}
static int argc_ok(const nxva_cell *p,unsigned int supplied,unsigned int count) {
    return p && supplied>=count+1 && p[0]==(nxva_cell)(count*4);
}
static unsigned int prefix_bytes(const char *s,unsigned int bytes,unsigned int limit) {
    unsigned int n=bytes<limit?bytes:limit;
    /* Input comes from the checked UTF-8 provider. Do not split a character. */
    if(n<bytes)while(n && (((unsigned char)s[n]&0xc0)==0x80))--n;
    return n;
}
static int output(const nxva_ops *ops,void *amx,const nxva_bounds *b,nxva_cell offset,
                  nxva_cell capacity,const nxvg_value *value) {
    nxva_cell *dest;unsigned int n,i,words;nxv_u32 packed;
    if(capacity<=0 || !span(ops,amx,b,offset,(nxv_u32)capacity,&dest))return fail(ops,amx,5);
    if(!value->is_text){memcpy(dest,&value->number,4);return 0;}
    for(n=0;n<256 && value->text[n];++n);
    if(n==256)return -1;
    n=prefix_bytes(value->text,n,(nxv_u32)capacity*4-1);words=n/4+1;
    for(i=0;i<words;++i) {
        unsigned int j;packed=0;
        for(j=0;j<4;++j)if(i*4+j<n)packed|=(nxv_u32)(unsigned char)value->text[i*4+j]<<(24-j*8);
        memcpy(dest+i,&packed,4);
    }
    return 0;
}
/* Read only the reserved prefix, packed or unpacked. Never call stock string
 * conversion before deciding whether an operand belongs to the VMC namespace. */
static int reserved(const nxva_ops *ops,void *amx,const nxva_bounds *b,nxva_cell offset) {
    unsigned int i;nxva_cell *ptr;nxv_u32 first,word,c;int packed;
    if(!span(ops,amx,b,offset,1,&ptr))return -1;
    memcpy(&first,ptr,4);packed=first>255;
    for(i=0;i<10;++i) {
        nxv_u32 cell_at=(nxv_u32)offset+(packed?i/4:i)*4;
        if(cell_at>0x7fffffffu || !span(ops,amx,b,(nxva_cell)cell_at,1,&ptr))return -1;
        memcpy(&word,ptr,4);c=packed?(word>>(24-(i%4)*8))&255:word;
        if(c>='A' && c<='Z')c=c-'A'+'a';
        if(c!=(unsigned int)(unsigned char)"nexus-vmc:"[i])return 0;
    }
    return 1;
}
void nxva_init(nxva_page *p){if(p)memset(p,0,sizeof(*p));}
int nxva_bind(nxva_page *p,void *amx,nxv_u64 epoch,nxvg_view *view,nxvc_client *client,nxv_u64 session,nxv_u64 owner) {
    nxv_info info;nxvg_value field;int r;
    if(!p || !amx || !view || !client || !epoch || epoch<=p->last_epoch || !session || !owner)return NXV_ARGUMENT;
    if(p->bound && !p->closed)return NXV_LIMIT;
    r=nxvc_card(client,session,&info);if(r!=NXV_OK)return r;
    /* field checks owner/session before checking the row index. END proves
     * that same owner on an empty card without inventing a synthetic row. */
    r=nxvg_field(view,session,owner,0,0,&field);
    if(r!=(info.save_count?NXV_OK:NXV_END))return r==NXV_OK?NXV_CORRUPT:r;
    p->amx=amx;p->view=view;p->client=client;p->session=session;p->owner=owner;
    p->epoch=p->last_epoch=epoch;p->bound=1;p->closed=0;return NXV_OK;
}
void nxva_dispose(nxva_page *p,nxv_u64 epoch){if(p && p->bound && p->epoch==epoch)p->closed=1;}
int nxva_dispatch(nxva_page *page,nxv_u64 epoch,const nxva_ops *ops,int op,void *amx,
                  const nxva_cell *p,unsigned int supplied) {
    nxva_bounds b;nxv_info info;nxvg_value value;nxva_cell *source;
    unsigned int count;int own=page && page->bound,r,second=0;
    if(!ops || !ops->snapshot || !ops->address || !ops->raise || !ops->forward || !amx)return -1;
    if(page && !page->bound)return -1;
    if(own && (page->amx!=amx || page->epoch!=epoch || page->closed))return -1;
    switch(op) {
    case NXVA_COPY:case NXVA_MOVE:case NXVA_COPY_FOLDER:count=4;second=1;break;
    case NXVA_DELETE:case NXVA_MKDIR:count=2;break;
    case NXVA_FORMAT:count=3;break;
    default:count=0;break;
    }
    if(count) {
        if(!argc_ok(p,supplied,count))return fail(ops,amx,25);
        if(own)return -9; /* No mutation is valid from the read-only page. */
        if(op==NXVA_FORMAT)return ops->forward(ops->context,op,amx,p);
        if(!bounds(ops,amx,&b))return fail(ops,amx,5);
        r=reserved(ops,amx,&b,p[1]);
        if(r==1)return -9;
        if(r<0)return fail(ops,amx,5);
        if(second){r=reserved(ops,amx,&b,p[2]);if(r==1)return -9;if(r<0)return fail(ops,amx,5);}
        return ops->forward(ops->context,op,amx,p);
    }
    if(op<NXVA_SYNC || op>NXVA_CLOSE)return -1;
    if(!own)return ops->forward(ops->context,op,amx,p);
    count=op==NXVA_GET?4:op==NXVA_UPDATE?3:0;
    if(!argc_ok(p,supplied,count))return fail(ops,amx,25);
    if(op==NXVA_CLOSE){page->closed=1;return 0;}
    r=nxvc_card(page->client,page->session,&info);if(r!=NXV_OK)return -1;
    if(op==NXVA_SYNC)return 1;
    if(op==NXVA_NUM)return (int)info.save_count;
    if(op==NXVA_FIELDS)return 9;
    if(p[1]<0 || (nxv_u32)p[1]>=info.save_count || p[2]<0 || p[2]>8)return -1;
    if(!bounds(ops,amx,&b))return fail(ops,amx,5);
    if(op==NXVA_GET) {
        r=nxvg_field(page->view,page->session,page->owner,(nxv_u32)p[1],(unsigned int)p[2],&value);
        return r==NXV_OK?output(ops,amx,&b,p[3],p[4],&value):-1;
    }
    if(p[2]!=0)return -9; /* Renaming is not a UI selection update. */
    if(!span(ops,amx,&b,p[3],1,&source))return fail(ops,amx,5);
    if(*source!=0 && *source!=1)return -1;
    return nxvg_select(page->view,page->session,page->owner,(nxv_u32)p[1],*source)==NXV_OK?0:-1;
}
