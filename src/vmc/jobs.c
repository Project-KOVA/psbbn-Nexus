/* SPDX-License-Identifier: MIT. Reserved tokens are never stock job pointers. */
#include "nexus_vmc_jobs.h"
#include <string.h>
typedef struct {nxvj_scope scope;int live;} page;
typedef struct {nxvj_scope scope;nxv_u32 token,logical;int live,kind,state;nxvg_job_ref job;nxvk_ticket cache;nxvg_property property;} job;
typedef struct {nxvj_scope scope;nxv_u32 logical;int live;nxvk_ticket cache;} binding;
typedef struct {nxv_u64 object,epoch;nxv_u32 serial;int live;nxvk_lease lease;} renderer;
struct nxvj_jobs {
    nxvg_view *view;nxvc_client *client;nxvk_cache *cache;nxv_u64 session,owner,last_session,last_epoch,frame;
    nxv_u32 serial,renderer_serial;int active,draining;page pages[8];job jobs[4];binding files[NXVK_SLOTS];renderer renders[NXVK_LEASES];
};
typedef char fits[(sizeof(nxvj_jobs)<=NXVJ_WORKSPACE)?1:-1];
typedef struct {nxva_cell *pointer;nxv_u32 cells;} output;
static int equal(nxvj_scope a,nxvj_scope b){return a.amx==b.amx && a.epoch==b.epoch;}
static int live(nxvj_jobs *j,nxvj_scope scope){unsigned int i;if(!j || !j->active)return 0;for(i=0;i<8;++i)if(j->pages[i].live && equal(j->pages[i].scope,scope))return 1;return 0;}
static int reserved(nxva_cell token){return ((nxv_u32)token&0xf0000000u)==0xd0000000u;}
static nxva_cell cell(nxv_u32 n){nxva_cell c;memcpy(&c,&n,4);return c;}
static job *find(nxvj_jobs *j,nxvj_scope scope,nxva_cell token,int kind){unsigned int i;if(!live(j,scope) || !reserved(token))return 0;for(i=0;i<4;++i)if(j->jobs[i].live && j->jobs[i].token==(nxv_u32)token && j->jobs[i].kind==kind && equal(j->jobs[i].scope,scope))return &j->jobs[i];return 0;}
static int fail(const nxvj_ops *ops,void *amx,int code){ops->memory.raise(ops->memory.context,amx,code);return -1;}
static int bounds(const nxvj_ops *ops,void *amx,nxva_bounds *b){return ops->memory.snapshot(ops->memory.context,amx,b)==NXV_OK && !(b->heap&3) && !(b->stack&3) && !(b->top&3) && b->heap<=b->stack && b->stack<=b->top && b->top<=b->extent && b->top<=0x7fffffffu;}
static int span(const nxvj_ops *ops,void *amx,const nxva_bounds *b,nxva_cell at,nxva_cell cells,output *out){nxv_u32 n=(nxv_u32)at,size;
    if(at<0 || (n&3) || cells<=0 || (nxv_u32)cells>0x1fffffffu)return 0;
    size=(nxv_u32)cells*4;
    if(!((n<b->heap && size<=b->heap-n) || (n>=b->stack && n<b->top && size<=b->top-n)))return 0;
    out->pointer=0;out->cells=(nxv_u32)cells;return ops->memory.address(ops->memory.context,amx,n,&out->pointer)==NXV_OK && out->pointer;
}
static int outputs(const nxvj_ops *ops,void *amx,const nxva_bounds *b,const nxva_cell *p,const nxva_cell *sizes,unsigned int count,output *out){unsigned int i,k;
    for(i=0;i<count;++i){if(!span(ops,amx,b,p[i],sizes[i],&out[i]))return 0;for(k=0;k<i;++k){nxv_u32 a=(nxv_u32)p[i],z=(nxv_u32)p[k];if(a<z+(nxv_u32)sizes[k]*4 && z<a+(nxv_u32)sizes[i]*4)return 0;}}return 1;
}
static void text(output out,const char *s){unsigned int i,k,n=0,limit=out.cells*4-1;nxv_u32 word;while(n<255 && s[n])++n;if(n>limit){n=limit;while(n && (((unsigned char)s[n]&0xc0)==0x80))--n;}for(i=0;i<n/4+1;++i){word=0;for(k=0;k<4;++k)if(i*4+k<n)word|=(nxv_u32)(unsigned char)s[i*4+k]<<(24-k*8);memcpy(out.pointer+i,&word,4);}}
static void number(output out,nxva_cell n){memcpy(out.pointer,&n,4);}
/* 3 means foreign prefix; reserved malformed URLs never fall through. */
static int locator(const nxvj_ops *ops,void *amx,const nxva_bounds *b,nxva_cell at,nxvg_location *where){char url[40];output out;unsigned int i;nxv_u32 first,w,c;int packed;
    if(!span(ops,amx,b,at,1,&out))return NXV_ARGUMENT;
    memcpy(&first,out.pointer,4);packed=first>255;
    for(i=0;i<sizeof(url);++i){nxv_u32 next=(nxv_u32)at+(packed?i/4:i)*4;if(next>0x7fffffffu || !span(ops,amx,b,(nxva_cell)next,1,&out))return NXV_ARGUMENT;memcpy(&w,out.pointer,4);c=packed?(w>>(24-(i%4)*8))&255:w;
        if(i<10){nxv_u32 lower=c;if(lower>='A' && lower<='Z')lower=lower-'A'+'a';if(lower!=(unsigned int)(unsigned char)"nexus-vmc:"[i])return 3;}
        if(c>255)return NXV_ARGUMENT;
        url[i]=(char)c;if(!c)return nxvg_route(url,0,where);
    }return NXV_ARGUMENT;
}
nxvj_jobs *nxvj_init(nxvj_workspace *work){nxvj_jobs *j;if(!work)return 0;j=(nxvj_jobs *)work;memset(j,0,sizeof(*j));return j;}
size_t nxvj_workspace_bytes(void){return sizeof(nxvj_jobs);}
int nxvj_bind(nxvj_jobs *j,nxvg_view *view,nxvc_client *client,nxvk_cache *cache,nxv_u64 session,nxv_u64 owner){nxv_info info;nxvg_value field;int r;
    if(!j || !view || !client || !cache || !session || session<=j->last_session || !owner)return NXV_ARGUMENT;
    if(j->active || j->draining)return NXV_LIMIT;
    r=nxvc_card(client,session,&info);if(r!=NXV_OK)return r;r=nxvg_field(view,session,owner,0,0,&field);if(r!=(info.save_count?NXV_OK:NXV_END))return r;
    j->view=view;j->client=client;j->cache=cache;j->session=j->last_session=session;j->owner=owner;j->active=1;return NXV_OK;
}
int nxvj_page_open(nxvj_jobs *j,nxvj_scope scope){unsigned int i;if(!j || !j->active || !scope.amx || !scope.epoch || scope.epoch<=j->last_epoch)return NXV_ARGUMENT;for(i=0;i<8;++i)if(j->pages[i].live && j->pages[i].scope.amx==scope.amx)return NXV_LIMIT;for(i=0;i<8;++i)if(!j->pages[i].live)break;if(i==8)return NXV_LIMIT;j->pages[i].scope=scope;j->pages[i].live=1;j->last_epoch=scope.epoch;return NXV_OK;}
static void discard_job(nxvj_jobs *j,job *p){if(p->state==1)nxvg_cancel(j->view,p->job);else if(p->cache.serial)nxvk_discard(j->cache,p->cache);p->live=0;}
void nxvj_page_close(nxvj_jobs *j,nxvj_scope scope){unsigned int i;if(!live(j,scope))return;for(i=0;i<4;++i)if(j->jobs[i].live && equal(j->jobs[i].scope,scope))discard_job(j,&j->jobs[i]);for(i=0;i<NXVK_SLOTS;++i)if(j->files[i].live && equal(j->files[i].scope,scope)){nxvk_discard(j->cache,j->files[i].cache);j->files[i].live=0;}for(i=0;i<8;++i)if(j->pages[i].live && equal(j->pages[i].scope,scope))j->pages[i].live=0;}
void nxvj_retire(nxvj_jobs *j,nxv_u64 session,nxv_u64 owner){unsigned int i;if(!j || !j->active || session!=j->session || owner!=j->owner)return;for(i=0;i<8;++i)if(j->pages[i].live)nxvj_page_close(j,j->pages[i].scope);j->active=0;j->draining=1;nxvg_retire(j->view,session,owner);nxvk_retire(j->cache,session,owner);}
int nxvj_drained(nxvj_jobs *j){return j && !j->active && !j->draining;}
static int start(nxvj_jobs *j,nxvj_scope scope,int kind,nxv_u32 index,nxv_u32 logical,nxva_cell *token){unsigned int i,k;job *p;int r;
    if(!live(j,scope))return NXV_STALE;
    for(i=0;i<4;++i)if(j->jobs[i].live && kind==NXVG_ICON && j->jobs[i].kind==kind && equal(j->jobs[i].scope,scope) && j->jobs[i].logical==logical)return NXV_LIMIT;
    for(i=0;i<4;++i)if(!j->jobs[i].live)break;
    if(i==4 || j->serial==0x0fffffffu)return NXV_LIMIT;
    p=&j->jobs[i];memset(p,0,sizeof(*p));
    r=nxvg_start(j->view,j->session,j->owner,index,kind,&p->job);if(r!=NXV_OK)return r;
    if(kind==NXVG_ICON)for(k=0;k<NXVK_SLOTS;++k)if(j->files[k].live && equal(j->files[k].scope,scope) && j->files[k].logical==logical){nxvk_discard(j->cache,j->files[k].cache);j->files[k].live=0;}
    p->scope=scope;p->token=0xd0000000u|++j->serial;p->logical=logical;p->kind=kind;p->state=p->live=1;*token=cell(p->token);return NXV_OK;
}
int nxvj_poll(nxvj_jobs *j,unsigned int units){unsigned int i,k;int r,status,cache_state;
    if(!j || (!j->active && !j->draining) || !units || units>8)return NXV_ARGUMENT;
    if(!nxvg_drained(j->view))nxvg_tick(j->view,units);
    cache_state=nxvk_state(j->cache,&status,0,0);if(cache_state!=NXVK_CLOSED)nxvk_poll(j->cache,units);
    if(j->draining){if(nxvg_drained(j->view) && nxvk_state(j->cache,0,0,0)==NXVK_CLOSED)j->draining=0;return j->draining?NXV_MORE:NXV_CANCELED;}
    {int exit_status,source_state=nxvc_state(j->client,&status,&exit_status);if(source_state==NXVC_RETIRING || source_state==NXVC_CLOSED || nxvk_state(j->cache,0,0,0)==NXVK_FAULT || nxvk_state(j->cache,0,0,0)==NXVK_CLOSED){nxvj_retire(j,j->session,j->owner);return NXV_IO;}}
    for(i=0;i<4;++i){job *p=&j->jobs[i];if(!p->live)continue;
        if(p->state==1){r=nxvg_info(j->view,p->job,&p->property);if(r==NXV_NOT_READY)continue;if(r!=NXV_OK){p->state=4;nxvg_cancel(j->view,p->job);continue;}
            if(p->kind==NXVG_INFO){r=nxvg_consume(j->view,p->job);p->state=r==NXV_OK?3:4;continue;}
            r=nxvk_submit(j->cache,j->view,p->job,&p->cache,&p->property);if(r==NXV_NOT_READY || r==NXV_LIMIT)continue;
            if(r==4){r=nxvg_consume(j->view,p->job);p->state=r==NXV_OK?3:4;}
            else if(r==NXV_MORE)p->state=2;else {nxvg_cancel(j->view,p->job);p->state=4;}
        }
        if(p->state==2){nxvk_lease probe;char path[1024];nxvg_property property;r=nxvk_acquire(j->cache,p->cache,&probe,path,&property);if(r==NXV_NOT_READY || r==NXV_LIMIT)continue;if(r!=NXV_OK){p->state=4;continue;}nxvk_release(j->cache,probe);
            for(k=0;k<NXVK_SLOTS;++k)if(!j->files[k].live)break;
            if(k==NXVK_SLOTS){nxvk_discard(j->cache,p->cache);p->state=4;continue;}
            j->files[k].live=1;j->files[k].scope=p->scope;j->files[k].logical=p->logical;j->files[k].cache=p->cache;p->state=3;
        }
    }return NXV_OK;
}
int nxvj_frame(nxvj_jobs *j,nxv_u64 frame,unsigned int units,int (*prior)(void *),void *context){if(j && frame && frame>j->frame){j->frame=frame;if(j->active || j->draining)nxvj_poll(j,units);}return prior?prior(context):NXV_ARGUMENT;}
int nxvj_render_bind(nxvj_jobs *j,nxvj_scope scope,unsigned int logical,nxv_u64 object,nxv_u64 epoch,nxvj_render_ref *out,char path[1024]){unsigned int i,k;nxvg_property property;int r;
    if(!out || !path)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));path[0]=0;if(!live(j,scope) || !object || !epoch)return NXV_STALE;
    for(i=0;i<NXVK_LEASES;++i)if(j->renders[i].live && j->renders[i].object==object)return NXV_LIMIT;
    for(i=0;i<NXVK_LEASES;++i)if(!j->renders[i].live)break;
    if(i==NXVK_LEASES || j->renderer_serial==0xffffffffu)return NXV_LIMIT;
    for(k=0;k<NXVK_SLOTS;++k)if(j->files[k].live && equal(j->files[k].scope,scope) && j->files[k].logical==logical)break;
    if(k==NXVK_SLOTS)return NXV_NOT_READY;
    r=nxvk_acquire(j->cache,j->files[k].cache,&j->renders[i].lease,path,&property);if(r!=NXV_OK)return r;j->renders[i].live=1;j->renders[i].object=object;j->renders[i].epoch=epoch;j->renders[i].serial=++j->renderer_serial;out->session=j->session;out->owner=j->owner;out->slot=i;out->serial=j->renderer_serial;return NXV_OK;
}
int nxvj_render_done(nxvj_jobs *j,nxvj_render_ref ref){renderer *p;int r;if(!j || ref.session!=j->session || ref.owner!=j->owner || ref.slot>=NXVK_LEASES)return NXV_STALE;p=&j->renders[ref.slot];if(!p->live || p->serial!=ref.serial)return NXV_STALE;r=nxvk_release(j->cache,p->lease);if(r==NXV_OK)p->live=0;return r;}
static int valid_date(const unsigned char *p){unsigned int y=(unsigned int)p[6]|((unsigned int)p[7]<<8),days;static const unsigned char months[]={31,28,31,30,31,30,31,31,30,31,30,31};if(!y || y>9999 || p[1]>59 || p[2]>59 || p[3]>23 || !p[5] || p[5]>12)return 0;days=months[p[5]-1];if(p[5]==2 && !(y%4) && (y%100 || !(y%400)))++days;return p[4] && p[4]<=days;}
int nxvj_dispatch(nxvj_jobs *j,nxvj_scope scope,const nxvj_ops *ops,int op,const nxva_cell *p,unsigned int supplied){
    unsigned int count,i;nxva_bounds b;nxva_cell token;output out[14];job *work;int kind,r;
    if(!ops || !scope.amx || !ops->memory.snapshot || !ops->memory.address || !ops->memory.raise || !ops->memory.forward)return -1;
    count=op==NXVJ_ICON_LOAD?6:op==NXVJ_ICON_SYNC?7:op==NXVJ_ICON_CANCEL?1:op==NXVJ_INFORMATION?2:op==NXVJ_SYNC?3:op==NXVJ_INFO_DATA?19:0;
    if(!count)return -1;
    if(!p || supplied<count+1 || p[0]!=(nxva_cell)(count*4))return fail(ops,scope.amx,25);
    if(op==NXVJ_ICON_LOAD || op==NXVJ_INFORMATION){nxvg_location where;nxva_cell at=op==NXVJ_ICON_LOAD?p[2]:p[1],dest=op==NXVJ_ICON_LOAD?p[3]:p[2];
        if(!bounds(ops,scope.amx,&b))return fail(ops,scope.amx,5);
        r=locator(ops,scope.amx,&b,at,&where);
        if(r==3 && !scope.epoch)return ops->memory.forward(ops->memory.context,op,scope.amx,p);
        if(r!=NXV_OK || where.kind!=NXVG_SAVE || !live(j,scope) || where.session!=j->session)return -1;
        if(op==NXVJ_ICON_LOAD && (p[1]<0 || p[1]>1023 || p[4]!=1 || p[5]<0 || p[5]>1 || p[6]<0 || p[6]>1))return -1;
        if(!span(ops,scope.amx,&b,dest,1,&out[0]))return fail(ops,scope.amx,5);
        r=start(j,scope,op==NXVJ_ICON_LOAD?NXVG_ICON:NXVG_INFO,where.index,op==NXVJ_ICON_LOAD?(nxv_u32)p[1]:0,&token);if(r!=NXV_OK)return -1;number(out[0],token);return 0;
    }
    token=op==NXVJ_SYNC?p[3]:p[1];kind=(op==NXVJ_SYNC || op==NXVJ_INFO_DATA)?NXVG_INFO:NXVG_ICON;
    if(!reserved(token)){if(!scope.epoch)return ops->memory.forward(ops->memory.context,op,scope.amx,p);return -1;}
    work=find(j,scope,token,kind);if(!work)return -1;
    if(op==NXVJ_ICON_CANCEL){discard_job(j,work);return 0;}
    if(!bounds(ops,scope.amx,&b))return fail(ops,scope.amx,5);
    if(op==NXVJ_SYNC){nxva_cell addresses[2]={p[1],p[2]},sizes[2]={1,1};if(!outputs(ops,scope.amx,&b,addresses,sizes,2,out))return fail(ops,scope.amx,5);number(out[0],work->state>=3?100:0);number(out[1],work->state==4?-1:0);if(work->state==4){discard_job(j,work);return 1;}return work->state>=3?1:0;}
    if(work->state<3)return op==NXVJ_ICON_SYNC?0:-1;
    if(work->state==4){discard_job(j,work);return -1;}
    if(op==NXVJ_ICON_SYNC){nxva_cell addresses[4]={p[2],p[3],p[4],p[5]},sizes[4]={1,1,p[6],p[7]};unsigned int n=p[5]==-1?3:4;
        if(!outputs(ops,scope.amx,&b,addresses,sizes,n,out))return fail(ops,scope.amx,5);
        number(out[0],work->property.icon_reason?1:0);number(out[1],work->property.icon_reason?1:0);text(out[2],n==3?work->property.title:work->property.line1);if(n==4)text(out[3],work->property.line2);work->live=0;return 1;
    }
    {nxva_cell addresses[14],sizes[14];int date[6]={0,0,0,0,0,0};nxv_info card;
        for(i=0;i<14;++i){addresses[i]=p[i+2];sizes[i]=1;}sizes[0]=p[16];sizes[1]=p[17];sizes[3]=p[18];sizes[4]=p[19];
        if(!outputs(ops,scope.amx,&b,addresses,sizes,14,out))return fail(ops,scope.amx,5);
        if(nxvc_card(j->client,j->session,&card)!=NXV_OK || work->property.allocated_clusters>NXV_MAX_CLUSTERS)return -1;
        if(card.image_bytes!=NXV_PS1_IMAGE_BYTES && (!ops->local_date || !valid_date(work->property.modified) || ops->local_date(ops->memory.context,work->property.modified,date)!=NXV_OK))return -1;
        text(out[0],work->property.directory);text(out[1],"Virtual Memory Card");number(out[2],(nxva_cell)(work->property.allocated_clusters*card.cluster_bytes));text(out[3],work->property.line1);text(out[4],work->property.line2);number(out[5],0);number(out[6],(work->property.mode&8)?1:0);for(i=0;i<6;++i)number(out[7+i],date[i]);number(out[13],work->property.icon_reason?1:0);work->live=0;return 0;
    }
}
