/* SPDX-License-Identifier: MIT. Independent Nexus ownership/locator bridge. */
#include "nexus_vmc_session.h"
#include <string.h>

typedef struct { nxv_u32 serial; int kind,active,joined,pending; } lease_record;
struct nxvb_session {
    nxv_workspace reader;
    nxv_card *card;
    nxv_u64 tag,last_tag;
    nxv_u32 serial;
    int state,executor;
    lease_record leases[4];
    nxvb_release release;
    void *release_context;
};
typedef char nxvb_fits[(sizeof(nxvb_session)<=NXVB_WORKSPACE)?1:-1];

static lease_record *find(nxvb_session *s,nxvb_lease lease) {
    lease_record *r;
    if(!s || !lease.session || lease.session!=s->tag || lease.slot>=4) return 0;
    r=&s->leases[lease.slot];
    return r->active && r->serial==lease.serial?r:0;
}
static void release_if_retired(nxvb_session *s) {
    unsigned int i; nxvb_release release; void *context;
    if(s->state!=NXVB_RETIRING || s->executor) return;
    for(i=0;i<4;i++) if(s->leases[i].active) return;
    nxv_close(s->card); s->card=0; s->state=NXVB_CLOSED; s->tag=0;
    release=s->release; context=s->release_context;
    s->release=0; s->release_context=0;
    release(context);
}
void nxvb_retire(nxvb_session *s) {
    unsigned int i;
    if(!s || s->state==NXVB_CLOSED) return;
    s->state=NXVB_RETIRING; nxv_cancel(s->card);
    for(i=0;i<4;i++) if(s->leases[i].joined) s->leases[i].active=0;
    release_if_retired(s);
}
static int ready(nxvb_session *s) {
    nxv_info info; int result;
    if(!s || s->state!=NXVB_LIVE) return NXV_STALE;
    if(s->executor) return NXV_LIMIT;
    result=nxv_get_info(s->card,&info);
    if(result<0 && result!=NXV_NOT_READY) nxvb_retire(s);
    return result;
}
nxvb_session *nxvb_init(nxvb_workspace *work) {
    nxvb_session *s;
    if(!work) return 0;
    s=(nxvb_session *)work; memset(s,0,sizeof(*s)); return s;
}
size_t nxvb_workspace_bytes(void) { return sizeof(nxvb_session); }
int nxvb_open(nxvb_session *s,const nxv_source *source,nxv_u64 tag,nxvb_release release,void *context) {
    int result;
    if(!s || !source || !release || !tag || tag<=s->last_tag) return NXV_ARGUMENT;
    if(s->state!=NXVB_CLOSED) return NXV_LIMIT;
    result=nxv_begin(&s->reader,source,tag,&s->card);
    if(result!=NXV_MORE) { if(s->card) nxv_close(s->card); s->card=0; return result; }
    s->tag=tag; s->last_tag=tag; s->release=release; s->release_context=context;
    s->state=NXVB_LIVE; return NXV_MORE;
}
int nxvb_acquire(nxvb_session *s,int kind,nxvb_lease *out) {
    unsigned int i; int result;
    if(!out) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    if(!s || kind<NXVB_LIST || kind>NXVB_PROPERTY) return NXV_ARGUMENT;
    if(s->state!=NXVB_LIVE) return NXV_STALE;
    result=ready(s);
    if(result!=NXV_OK && !(result==NXV_NOT_READY && kind==NXVB_LIST)) return result;
    for(i=0;i<4;i++) if(!s->leases[i].active) break;
    if(i==4 || s->serial==0xffffffffu) return NXV_LIMIT;
    memset(&s->leases[i],0,sizeof(s->leases[i]));
    s->leases[i].active=1; s->leases[i].kind=kind; s->leases[i].serial=++s->serial;
    out->session=s->tag; out->slot=i; out->serial=s->serial; return NXV_OK;
}
int nxvb_claim(nxvb_session *s,nxvb_lease lease,nxv_card **out) {
    lease_record *r;
    if(!out) return NXV_ARGUMENT;
    *out=0; r=find(s,lease);
    if(!r || r->joined || s->state!=NXVB_LIVE) return NXV_STALE;
    if(s->executor) return NXV_LIMIT;
    s->executor=(int)lease.slot+1; *out=s->card; return NXV_OK;
}
int nxvb_yield(nxvb_session *s,nxvb_lease lease) {
    if(!find(s,lease) || s->executor!=(int)lease.slot+1) return NXV_STALE;
    s->executor=0; release_if_retired(s); return NXV_OK;
}
int nxvb_joined(nxvb_session *s,nxvb_lease lease,int pending) {
    lease_record *r=find(s,lease); int result;
    if(!r || r->joined) return NXV_STALE;
    if(s->executor && (pending || s->executor==(int)lease.slot+1)) return NXV_LIMIT;
    r->joined=1;
    if(s->state!=NXVB_LIVE) { r->active=0; release_if_retired(s); return NXV_STALE; }
    result=pending?ready(s):NXV_OK;
    if(result!=NXV_OK) {
        r->active=0; release_if_retired(s); return result;
    }
    r->pending=pending!=0;
    if(!pending) r->active=0;
    return NXV_OK;
}
int nxvb_publishable(nxvb_session *s,nxvb_lease lease) {
    lease_record *r=find(s,lease);
    if(!r || !r->joined || !r->pending || s->state!=NXVB_LIVE) return NXV_STALE;
    return ready(s);
}
int nxvb_consume(nxvb_session *s,nxvb_lease lease) {
    int result=nxvb_publishable(s,lease);
    if(result!=NXV_OK) return result;
    s->leases[lease.slot].active=0; return NXV_OK;
}
int nxvb_state(const nxvb_session *s,unsigned int *count) {
    unsigned int i;
    if(!s || !count) return NXV_ARGUMENT;
    *count=0;
    for(i=0;i<4;i++) if(s->leases[i].active) ++*count;
    return s->state;
}
static char digit(unsigned int value) { return "0123456789abcdef"[value&15]; }
int nxvb_locator(nxvb_session *s,nxv_save_ref ref,char *out,size_t bytes) {
    nxv_save save; unsigned int i; int result;
    if(!out || bytes<NXVB_LOCATOR_BYTES) return NXV_ARGUMENT;
    out[0]=0; result=ready(s); if(result!=NXV_OK) return result;
    if(ref.session!=s->tag) return NXV_STALE;
    result=nxv_get_save(s->card,ref.index,&save); if(result!=NXV_OK) return result;
    memcpy(out,"nexus-vmc:",10);
    for(i=0;i<16;i++) out[10+i]=digit((unsigned int)(ref.session>>((15-i)*4)));
    out[26]='/';
    for(i=0;i<8;i++) out[27+i]=digit(ref.index>>((7-i)*4));
    out[35]=0; return NXV_OK;
}
static int hex(char c) {
    if(c>='0' && c<='9') return c-'0';
    if(c>='a' && c<='f') return c-'a'+10;
    return -1;
}
int nxvb_route(nxvb_session *s,const char *url,int mutation,nxv_save_ref *out) {
    const char *scheme="nexus-vmc:"; unsigned int i; nxv_u64 tag=0; nxv_u32 index=0;
    nxv_save save; int value,result;
    if(!url || !out) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    /* Claim malformed/case-variant reserved locators before ordinary dispatch. */
    for(i=0;i<10;i++) {
        char c=url[i];
        if(c>='A' && c<='Z') c=(char)(c-'A'+'a');
        if(c!=scheme[i]) return NXVB_PASSTHROUGH;
    }
    if(mutation) return NXVB_READ_ONLY;
    if(memcmp(url,scheme,10)) return NXV_ARGUMENT;
    for(i=0;i<16;i++) {
        value=hex(url[10+i]); if(value<0) return NXV_ARGUMENT;
        tag=(tag<<4)|(unsigned int)value;
    }
    if(url[26]!='/') return NXV_ARGUMENT;
    for(i=0;i<8;i++) {
        value=hex(url[27+i]); if(value<0) return NXV_ARGUMENT;
        index=(index<<4)|(unsigned int)value;
    }
    if(url[35]) return NXV_ARGUMENT;
    result=ready(s); if(result!=NXV_OK) return result;
    if(tag!=s->tag) return NXV_STALE;
    result=nxv_get_save(s->card,index,&save);
    if(result!=NXV_OK) return result;
    *out=save.reference; return NXV_OK;
}
