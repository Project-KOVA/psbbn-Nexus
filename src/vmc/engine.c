/* SPDX-License-Identifier: MIT. Exact pinned engine layout, separate userdata. */
#include "nexus_vmc_engine.h"
#include "nexus_vmc_jobs.h"
#include "nexus_vmc_process.h"
#include "engine_addresses.h"
#include <string.h>
#define TAG 0x4e58564du
#define FILE_OPTION 0x46494c45
typedef unsigned long pointer_word;
extern int nxve_amx_userdata(void *,unsigned int,void **);
extern int nxve_amx_addr(void *,int,int **);
extern int nxve_amx_raise(void *,int);
extern int nxve_amx_allot(void *,int,int *,int **);
extern int nxve_amx_release(void *,int);
extern void *nxve_script_get(void *,unsigned int);
extern void *nxve_script_set(void *,unsigned int,void *);
extern void *nxve_script_del(void *,unsigned int);
extern void nxve_script_callback(void *,int,unsigned int,void (*)(void *));
extern void nxve_prior_runall(void);
extern void nxve_prior_destructor(void *,int);
extern void *nxve_object(int);
extern void *nxve_graph(void);
extern int nxve_reload_run(void *,void *);
extern int nxve_prior_option(void *,const int *);
extern int nxve_ccc(unsigned char *,int,const unsigned char *);
extern long long nxve_t2c(int,int,int,int,int,int);
extern long long nxve_local(long long);
extern long long nxve_clip(long long);
extern void nxve_c2t(long long,int *,int *,int *,int *,int *,int *);
extern void *nxve_dlsym(void *,const char *);
#ifndef NXVE_HOST
char **environ;
#else
extern char **environ;
#endif
typedef struct {
    void *script,*amx;nxvj_scope scope,cache_scope;nxva_page data;
    int live,ready,kind;
} engine_page;
typedef struct {void *object;nxv_u64 epoch;nxvj_render_ref ref;int live;} engine_render;
static nxvc_workspace client_work;static nxvg_workspace view_work;static nxvk_workspace cache_work;static nxvj_workspace jobs_work;
static struct {
    nxvc_client *client;nxvg_view *view;nxvk_cache *cache;nxvj_jobs *jobs;nxvp_process process;
    nxv_u64 session,page_epoch,object_epoch,frame;int initialized,phase,view_ready,jobs_ready;
    char cache_helper[1024],cache_base[768];void *runtime[NXVE_MISSING_COUNT];engine_page pages[8];engine_render renders[32];
} engine;
static unsigned int word(const void *p){unsigned int n;memcpy(&n,p,4);return n;}
static void *pointer(unsigned int n){return (void *)(pointer_word)n;}
static void *script(void *amx){void *s=0;if(!amx || nxve_amx_userdata(amx,0x52435350u,&s) || !s || (char *)s+8!=(char *)amx)return 0;return s;}
static engine_page *page_for(void *amx){unsigned int i;void *s=script(amx);engine_page *p;if(!s)return 0;p=nxve_script_get(s,TAG);for(i=0;i<8;++i)if(p==&engine.pages[i] && p->live && p->amx==amx && p->script==s)return p;return 0;}
static int snapshot(void *context,void *amx,nxva_bounds *out){void *s=script(amx),*base;unsigned int extent,data;(void)context;if(!s)return NXV_STALE;base=pointer(word(amx));extent=word((char *)s+0x84);data=base?word((char *)base+16):0;
    if(!base || base!=pointer(word((char *)s+0x80)) || extent<52 || extent>4194304 || data<52 || data>extent || (data&3))return NXV_ARGUMENT;
    out->heap=word((char *)amx+24);out->stack=word((char *)amx+32);out->top=word((char *)amx+36);out->extent=extent-data;
    return out->heap<=out->stack && out->stack<=out->top && out->top<=out->extent?NXV_OK:NXV_ARGUMENT;
}
static int address(void *ctx,void *amx,unsigned int at,int **out){(void)ctx;return nxve_amx_addr(amx,(int)at,out)?NXV_ARGUMENT:NXV_OK;}
static void raise_error(void *ctx,void *amx,int code){(void)ctx;nxve_amx_raise(amx,code);}
static int forward(void *ctx,int op,void *amx,const int *params){(void)ctx;return nxve_forward_native(op,amx,params);}
static int local_date(void *ctx,const unsigned char p[8],int out[6]){long long value;(void)ctx;value=nxve_t2c((int)p[6]|((int)p[7]<<8),p[5],p[4],p[3],p[2],p[1]);value=nxve_clip(nxve_local(value));nxve_c2t(value,&out[0],&out[1],&out[2],&out[3],&out[4],&out[5]);return NXV_OK;}
static const nxvj_ops ops={{0,snapshot,address,raise_error,forward},local_date};
static int codec(void *ctx,const unsigned char *source,unsigned int n,char *out,unsigned int capacity){unsigned char input[65];unsigned int i;(void)ctx;if(n>64 || capacity<256)return -1;memcpy(input,source,n);input[n]=0;memset(out,0,capacity);nxve_ccc((unsigned char *)out,(int)capacity,input);for(i=0;i<capacity && out[i];++i);return i<capacity?(int)i:-1;}
static unsigned int parameters(void *amx,const int *p){nxva_bounds b;pointer_word data,at;unsigned int bytes;if(!p || snapshot(0,amx,&b)!=NXV_OK)return 0;data=(pointer_word)pointer(word(amx))+word((char *)pointer(word(amx))+16);at=(pointer_word)p;if(at<data || at-data>b.top || ((at-data)&3) || at-data<b.stack || b.top-(at-data)<4)return 0;bytes=(unsigned int)(b.top-(at-data));return bytes/4;}
static int vm_span(void *amx,int at,unsigned int cells,int **out){nxva_bounds b;unsigned int n=(unsigned int)at,bytes;if(snapshot(0,amx,&b)!=NXV_OK || at<0 || (n&3) || !cells || cells>0x1fffffffu)return 0;bytes=cells*4;if(!((n<b.heap && bytes<=b.heap-n) || (n>=b.stack && n<b.top && bytes<=b.top-n)))return 0;return address(0,amx,n,out)==NXV_OK;}
static int string(void *amx,int at,char *out,unsigned int capacity){int *p;unsigned int i,first,packed,n;if(!capacity || !vm_span(amx,at,1,&p))return 0;first=word(p);packed=first>255;
    for(i=0;i<capacity;++i){unsigned int next=(unsigned int)at+(packed?i/4:i)*4;if(next>0x7fffffffu || !vm_span(amx,(int)next,1,&p))return 0;n=word(p);n=packed?(n>>(24-(i%4)*8))&255:n;if(n>255)return 0;out[i]=(char)n;if(!n)return 1;}out[capacity-1]=0;return 0;
}
static void literal(int *p,const char *text){unsigned int n=(unsigned int)strlen(text),i,k,w;for(i=0;i<n/4+1;++i){w=0;for(k=0;k<4;++k)if(i*4+k<n)w|=(unsigned int)(unsigned char)text[i*4+k]<<(24-k*8);memcpy(p+i,&w,4);}}
static int option_text(void *amx,int object,const char *text){int at,*p,r;unsigned int cells=((unsigned int)strlen(text)+4)/4;if(nxve_amx_allot(amx,(int)cells,&at,&p))return 0;literal(p,text);{int args[4]={12,object,FILE_OPTION,at};r=nxve_prior_option(amx,args);}nxve_amx_release(amx,at);return r;}
static void release_render(engine_render *r){if(r->live && nxvj_render_done(engine.jobs,r->ref)==NXV_OK)r->live=0;}
static int clear_render(void *amx,int object,engine_render *r){if(!r->live)return 1;if(option_text(amx,object,"")!=1)return 0;nxve_reload_run(r->object,nxve_graph());if((int)word((char *)r->object+0x32c)>=0 || word((char *)r->object+0x330))return 0;release_render(r);return !r->live;}
static void destroy_page(void *amx){engine_page *p=page_for(amx);if(!p)return;if(p->ready){nxva_dispose(&p->data,p->scope.epoch);nxvj_page_close(engine.jobs,p->scope);}nxve_script_del(p->script,TAG);p->live=p->ready=0;}
static int ready_page(engine_page *p){int r;if(p->ready)return NXV_OK;if(p->kind==NXVE_THUMB){r=nxva_bind(&p->data,p->amx,p->scope.epoch,engine.view,engine.client,engine.session,engine.session);if(r!=NXV_OK)return r;}r=nxvj_page_open(engine.jobs,p->scope);if(r==NXV_OK)p->ready=1;return r;}
int nxve_bind_page(void *amx,int kind,void *owner_amx){unsigned int i;void *s;engine_page *p,*owner=owner_amx?page_for(owner_amx):0;if(engine.phase!=1 && engine.phase!=2)return NXV_NOT_READY;s=script(amx);if(!s || kind<NXVE_THUMB || kind>NXVE_INFO || nxve_script_get(s,TAG) || (owner_amx && !owner))return NXV_ARGUMENT;
    for(i=0;i<8;++i)if(!engine.pages[i].live)break;
    if(i==8 || engine.page_epoch==~(nxv_u64)0)return NXV_LIMIT;
    p=&engine.pages[i];p->amx=amx;p->script=s;p->kind=kind;p->scope.amx=amx;p->scope.epoch=++engine.page_epoch;p->cache_scope=owner?owner->cache_scope:p->scope;p->live=1;p->ready=0;
    nxve_script_set(s,TAG,p);nxve_script_callback(s,1,TAG,destroy_page);if(engine.phase==2)return ready_page(p);return NXV_MORE;
}
static void initialize(void){if(engine.initialized)return;engine.client=nxvc_init(&client_work);engine.view=nxvg_init(&view_work);engine.cache=nxvk_init(&cache_work);engine.jobs=nxvj_init(&jobs_work);nxvp_init(&engine.process);engine.initialized=1;}
void *nxve_runtime_address(unsigned int index){return index<NXVE_MISSING_COUNT?engine.runtime[index]:0;}
static int resolve_runtime(void)
{
    unsigned int i;
    for(i=0;i<NXVE_MISSING_COUNT;++i){
        if(!engine.runtime[i])engine.runtime[i]=nxve_dlsym(0,nxve_missing_names[i]);
        if(!engine.runtime[i])return 0;
    }
    return 1;
}
static int activate(const char *helper,const char *backing,const char *cache_helper,const char *cache_base,
                    nxv_u64 offset,nxv_u64 length,const char *card){void *env;int r;if(engine.phase || !cache_helper || !cache_base || strlen(cache_helper)>=sizeof(engine.cache_helper) || strlen(cache_base)>=sizeof(engine.cache_base))return NXV_LIMIT;initialize();if(engine.session==~(nxv_u64)0)return NXV_LIMIT;env=nxve_dlsym(0,"environ");if(!env || !resolve_runtime())return NXV_UNSUPPORTED;environ=*(char ***)env;++engine.session;engine.view_ready=engine.jobs_ready=0;strcpy(engine.cache_helper,cache_helper);strcpy(engine.cache_base,cache_base);r=nxvp_start(&engine.process,engine.client,helper,backing,offset,length,card,engine.session);if(r==NXV_MORE)engine.phase=1;return r;}
int nxve_activate(const char *helper,const char *backing,const char *cache_helper,const char *cache_base){
    return activate(helper,backing,cache_helper,cache_base,4096,16809984,"card.bin");
}
void nxve_retire(void){unsigned int i;if(!engine.phase)return;for(i=0;i<8;++i)if(engine.pages[i].live)destroy_page(engine.pages[i].amx);if(engine.jobs_ready)nxvj_retire(engine.jobs,engine.session,engine.session);else {if(engine.view_ready)nxvg_retire(engine.view,engine.session,engine.session);else nxvc_retire(engine.client,engine.session);if(nxvk_state(engine.cache,0,0,0)!=NXVK_CLOSED)nxvk_retire(engine.cache,engine.session,engine.session);}engine.phase=3;}
int nxve_phase(void){return engine.phase;}
static int run_prior(void *ctx){(void)ctx;nxve_prior_runall();return 0;}
void nxve_run_all(void){int status,exit_status;unsigned int i,k;nxv_info info;
    if(engine.phase==1){nxvc_poll(engine.client,8);status=nxvc_card(engine.client,engine.session,&info);if(status==NXV_OK){
        if(nxvg_bind(engine.view,engine.client,engine.session,engine.session,codec,0)!=NXV_OK){nxve_retire();goto prior;}
        engine.view_ready=1;if(nxvk_open(engine.cache,engine.cache_helper,engine.cache_base,engine.session,engine.session)!=NXV_MORE || nxvj_bind(engine.jobs,engine.view,engine.client,engine.cache,engine.session,engine.session)!=NXV_OK){nxve_retire();goto prior;}
        engine.jobs_ready=1;engine.phase=2;
        for(k=0;k<8;++k){engine_page *p=0;for(i=0;i<8;++i)if(engine.pages[i].live && !engine.pages[i].ready && (!p || engine.pages[i].scope.epoch<p->scope.epoch))p=&engine.pages[i];if(!p)break;if(ready_page(p)!=NXV_OK){nxve_retire();break;}}
    }else {int state=nxvc_state(engine.client,&status,&exit_status);if(state==NXVC_RETIRING || state==NXVC_CLOSED)nxve_retire();}}
    if(engine.jobs_ready && engine.phase){nxvj_frame(engine.jobs,++engine.frame,8,run_prior,0);if(engine.phase==2 && nxvj_drained(engine.jobs))nxve_retire();if(engine.phase==3 && nxvj_drained(engine.jobs))engine.phase=0;return;}
    if(engine.phase==3){if(engine.view_ready)nxvg_tick(engine.view,8);else nxvc_poll(engine.client,8);if(nxvk_state(engine.cache,0,0,0)!=NXVK_CLOSED)nxvk_poll(engine.cache,8);if(nxvc_state(engine.client,&status,&exit_status)==NXVC_CLOSED && nxvk_state(engine.cache,0,0,0)==NXVK_CLOSED)engine.phase=0;}
prior:nxve_prior_runall();
}
int nxve_data_entry(int op,void *amx,int *p){engine_page *page=page_for(amx);unsigned int count;if(!page && op<NXVA_COPY)return forward(0,op,amx,p);count=parameters(amx,p);if(!count){nxve_amx_raise(amx,5);return -1;}if(page && (!page->ready || page->kind!=NXVE_THUMB)){if(op==NXVA_SYNC)return 0;return -1;}return nxva_dispatch(page?&page->data:0,page?page->scope.epoch:0,&ops.memory,op,amx,p,count);}
int nxve_job_entry(int op,void *amx,int *p){engine_page *page=page_for(amx);nxvj_scope scope;unsigned int count=parameters(amx,p);if(!count){nxve_amx_raise(amx,5);return -1;}scope.amx=amx;scope.epoch=page?page->scope.epoch:0;return nxvj_dispatch(engine.jobs,scope,&ops,op,p,count);}
int nxve_set_option(void *amx,int *p){engine_page *page=page_for(amx);char input[1024],path[1024];void *object,*self,*handle=0;unsigned int i,k,logical=0;engine_render *old=0,*next=0;nxvj_render_ref ref;int r;
    if(!page || !page->ready)return nxve_prior_option(amx,p);
    if(parameters(amx,p)<4 || p[0]!=12){nxve_amx_raise(amx,25);return -1;}
    if(p[2]!=FILE_OPTION)return nxve_prior_option(amx,p);
    if(!string(amx,p[3],input,sizeof(input)))return -1;
    object=nxve_object(p[1]);if(!object || nxve_amx_userdata(amx,0x4a424f48u,&handle))return -1;
    self=nxve_object((int)(pointer_word)handle);if(!self || word((char *)self+24)!=word((char *)object+24))return -1;
    for(i=0;i<32;++i){if(engine.renders[i].live && engine.renders[i].object==object)old=&engine.renders[i];if(!engine.renders[i].live && !next)next=&engine.renders[i];}
    if(old && !clear_render(amx,p[1],old))return -1;
    if(old)next=old;
    if(strncmp(input,"/opt0/cache/ictmp",17))return nxve_prior_option(amx,p);
    if(strlen(input)!=21)return -1;
    for(k=17;k<21;++k){if(input[k]<'0' || input[k]>'9')return -1;logical=logical*10+(unsigned int)(input[k]-'0');}
    if(!next || (word((char *)object+16)!=NXVE_ICON_VTABLE && word((char *)object+16)!=NXVE_ICON_VTABLE+8) || engine.object_epoch==~(nxv_u64)0)return -1;
    r=nxvj_render_bind(engine.jobs,page->cache_scope,logical,(nxv_u64)(pointer_word)object,++engine.object_epoch,&ref,path);if(r!=NXV_OK)return -1;
    next->object=object;next->epoch=engine.object_epoch;next->ref=ref;next->live=1;r=option_text(amx,p[1],path);
    if(r!=1 && !clear_render(amx,p[1],next))nxve_retire();
    return r;
}
void nxve_icon_destructor(void *object,int deleting){engine_render *p=0;unsigned int i;for(i=0;i<32;++i)if(engine.renders[i].live && engine.renders[i].object==object){p=&engine.renders[i];break;}nxve_prior_destructor(object,deleting);if(p)release_render(p);}
#define DATA(name,op) int name(void *amx,int *p){return nxve_data_entry(op,amx,p);}
DATA(nxve_dat_sync,NXVA_SYNC) DATA(nxve_dat_num,NXVA_NUM) DATA(nxve_dat_fields,NXVA_FIELDS) DATA(nxve_dat_get,NXVA_GET) DATA(nxve_dat_update,NXVA_UPDATE) DATA(nxve_dat_close,NXVA_CLOSE)
DATA(nxve_copy,NXVA_COPY) DATA(nxve_move,NXVA_MOVE) DATA(nxve_copy_folder,NXVA_COPY_FOLDER) DATA(nxve_delete,NXVA_DELETE) DATA(nxve_mkdir,NXVA_MKDIR) DATA(nxve_format,NXVA_FORMAT)
#define JOB(name,op) int name(void *amx,int *p){return nxve_job_entry(op,amx,p);}
JOB(nxve_icon_load,NXVJ_ICON_LOAD) JOB(nxve_icon_sync,NXVJ_ICON_SYNC) JOB(nxve_icon_cancel,NXVJ_ICON_CANCEL) JOB(nxve_information,NXVJ_INFORMATION) JOB(nxve_info_sync,NXVJ_SYNC) JOB(nxve_info_data,NXVJ_INFO_DATA)
