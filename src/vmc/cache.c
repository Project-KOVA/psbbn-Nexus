/* SPDX-License-Identifier: MIT. Serialized cache owner; helper owns filesystem I/O. */
#define _GNU_SOURCE 1
#include "nexus_vmc_cache.h"
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#define CMD 0x4b43584eu
#define ACK 0x4b41584eu
typedef struct {nxv_u32 serial,holds;int live,ready,discard;nxvg_property property;} slot;
typedef struct {nxv_u32 serial,slot,ticket;int live;} lease;
struct nxvk_cache {
    nxv_u64 session,owner,last_session;int state,status,pid,in,out,reaped,never_started,lost,stopped,orphaned,hello,exit_status,closing_ack;
    unsigned int reaps;nxv_u32 serial,lease_serial,op,request,index,length,tx,rx;
    char base[768],directory[832];unsigned char header[32],reply[32],blob[NXVK_BLOB_MAX];
    slot slots[NXVK_SLOTS];lease leases[NXVK_LEASES];
};
typedef char nxvk_fits[(sizeof(nxvk_cache)<=NXVK_WORKSPACE)?1:-1];
extern char **environ;
static nxv_u32 u32(const unsigned char *p){return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);}
static void put(unsigned char *p,nxv_u32 n){unsigned int i;for(i=0;i<4;++i)p[i]=(unsigned char)(n>>(i*8));}
static void decimal(nxv_u64 n,char *out){char rev[20];unsigned int at=0,i;do{rev[at++]=(char)('0'+n%10);n/=10;}while(n);for(i=0;i<at;++i)out[i]=rev[at-i-1];out[at]=0;}
static void directory(nxvk_cache *c){char n[21];unsigned int i;size_t at=strlen(c->base);const char *hex="0123456789abcdef";memcpy(c->directory,c->base,at);memcpy(c->directory+at,"/nxv-",5);at+=5;for(i=0;i<16;++i)c->directory[at++]=hex[(unsigned int)(c->session>>((15-i)*4))&15];c->directory[at++]='-';decimal((unsigned int)c->pid,n);strcpy(c->directory+at,n);}
static int absolute(const char *s,unsigned int limit){unsigned int n;if(!s || s[0]!='/')return 0;for(n=0;n<limit && s[n];++n)if((unsigned char)s[n]<32)return 0;return n>1 && n<limit;}
nxvk_cache *nxvk_init(nxvk_workspace *w){nxvk_cache *c;if(!w)return 0;c=(nxvk_cache *)w;memset(c,0,sizeof(*c));c->in=c->out=-1;return c;}
size_t nxvk_workspace_bytes(void){return sizeof(nxvk_cache);}
static int alive(nxvk_cache *c){int status=0,r;if(c->reaped || c->never_started)return 0;r=(int)waitpid((pid_t)c->pid,&status,WNOHANG);if(!r || (r<0 && errno==EINTR))return 1;if(r!=c->pid){if(errno==ECHILD)c->lost=1;return -1;}c->reaped=1;++c->reaps;c->exit_status=WIFEXITED(status)?WEXITSTATUS(status):255;return 0;}
static int holds(nxvk_cache *c){unsigned int i;for(i=0;i<NXVK_LEASES;++i)if(c->leases[i].live)return 1;return 0;}
static void fault(nxvk_cache *c,int status){c->status=status;c->state=NXVK_FAULT;c->orphaned=1;if(!c->stopped){c->stopped=1;if(c->pid>0 && !c->reaped && !c->lost)kill((pid_t)c->pid,SIGTERM);if(c->out>=0)shutdown(c->out,SHUT_WR);}}
static void close_transport(nxvk_cache *c){if(c->in>=0)close(c->in);if(c->out>=0)close(c->out);c->in=c->out=-1;c->pid=0;c->state=NXVK_CLOSED;}
static int prepare(int *fd){int n,flags;if(*fd<3){n=fcntl(*fd,F_DUPFD,3);close(*fd);*fd=n;if(n<0)return -1;}flags=fcntl(*fd,F_GETFD);return flags<0 || fcntl(*fd,F_SETFD,flags|FD_CLOEXEC)<0?-1:0;}
int nxvk_open(nxvk_cache *c,const char *helper,const char *base,nxv_u64 tag,nxv_u64 owner){
    int a[2]={-1,-1},b[2]={-1,-1},flags;unsigned int i;pid_t pid;struct rlimit limit;struct sigaction action,defaults;sigset_t empty;char number[21];char *args[4];
    if(!c || !absolute(helper,1024) || !absolute(base,768) || !tag || tag<=c->last_session || !owner)return NXV_ARGUMENT;
    if(c->state!=NXVK_CLOSED)return NXV_LIMIT;
    if(sigaction(SIGCHLD,0,&action) || action.sa_handler!=SIG_DFL || (action.sa_flags&SA_NOCLDWAIT))return NXV_UNSUPPORTED;
    if(getrlimit(RLIMIT_NOFILE,&limit) || limit.rlim_cur==RLIM_INFINITY || limit.rlim_cur>65536)return NXV_LIMIT;
    c->session=c->last_session=tag;c->owner=owner;c->state=NXVK_STARTING;c->status=NXV_MORE;c->pid=0;c->in=c->out=-1;
    c->reaped=c->lost=c->stopped=c->orphaned=c->hello=c->closing_ack=0;c->never_started=1;c->serial=c->lease_serial=c->op=c->tx=c->rx=0;
    memset(c->slots,0,sizeof(c->slots));memset(c->leases,0,sizeof(c->leases));strcpy(c->base,base);decimal(tag,number);
    args[0]=(char *)helper;args[1]=(char *)base;args[2]=number;args[3]=0;
    memset(&defaults,0,sizeof(defaults));defaults.sa_handler=SIG_DFL;sigemptyset(&defaults.sa_mask);sigemptyset(&empty);
    if(socketpair(AF_UNIX,SOCK_STREAM,0,a) || socketpair(AF_UNIX,SOCK_STREAM,0,b))goto failed;
    for(i=0;i<2;++i)if(prepare(&a[i]) || prepare(&b[i]))goto failed;
    flags=fcntl(a[0],F_GETFL);if(flags<0 || fcntl(a[0],F_SETFL,flags|O_NONBLOCK)<0)goto failed;
    flags=fcntl(b[0],F_GETFL);if(flags<0 || fcntl(b[0],F_SETFL,flags|O_NONBLOCK)<0)goto failed;
    pid=fork();if(pid<0)goto failed;
    if(!pid){int fd;if(sigaction(SIGTERM,&defaults,0) || sigaction(SIGINT,&defaults,0) || sigaction(SIGIO,&defaults,0) || sigaction(SIGPIPE,&defaults,0) || sigprocmask(SIG_SETMASK,&empty,0))_exit(127);if(dup2(a[1],0)<0 || dup2(b[1],1)<0)_exit(127);for(fd=3;fd<(int)limit.rlim_cur;++fd)close(fd);execve(helper,args,environ);_exit(127);}
    close(a[1]);close(b[1]);c->out=a[0];c->in=b[0];c->pid=(int)pid;c->never_started=0;directory(c);return NXV_MORE;
failed:
    for(i=0;i<2;++i){if(a[i]>=0)close(a[i]);if(b[i]>=0)close(b[i]);}fault(c,NXV_IO);return NXV_MORE;
}
static void command(nxvk_cache *c,nxv_u32 op,nxv_u32 index,nxv_u32 length){
    if(c->serial==0xffffffffu){fault(c,NXV_LIMIT);return;}
    c->op=op;c->request=++c->serial;c->index=index;c->length=length;c->tx=c->rx=0;memset(c->header,0,32);
    put(c->header,CMD);put(c->header+4,1);put(c->header+8,op);put(c->header+12,c->request);put(c->header+16,index);put(c->header+20,length);put(c->header+24,(nxv_u32)c->session);put(c->header+28,(nxv_u32)(c->session>>32));
}
static slot *find(nxvk_cache *c,nxvk_ticket t){if(!c || c->state==NXVK_CLOSED || t.session!=c->session || t.owner!=c->owner || t.slot>=NXVK_SLOTS)return 0;return c->slots[t.slot].live && c->slots[t.slot].serial==t.serial?&c->slots[t.slot]:0;}
int nxvk_submit(nxvk_cache *c,nxvg_view *view,nxvg_job_ref ref,nxvk_ticket *out,nxvg_property *property){
    const unsigned char *bytes;nxv_u32 length;unsigned int i;int r;
    if(!out || !property)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));memset(property,0,sizeof(*property));
    if(!c || ref.session!=c->session || ref.owner!=c->owner)return NXV_STALE;
    if(c->state!=NXVK_READY || c->op)return NXV_NOT_READY;
    for(i=0;i<NXVK_SLOTS;++i)if(!c->slots[i].live)break;
    if(i==NXVK_SLOTS || c->serial==0xffffffffu)return NXV_LIMIT;
    r=nxvg_cache(view,ref,&bytes,&length,property);if(r!=NXV_OK)return r;
    if(!bytes || length<984 || length>NXVK_BLOB_MAX){memset(property,0,sizeof(*property));return NXV_CORRUPT;}
    memcpy(c->blob,bytes,length);r=nxvg_consume(view,ref);if(r!=NXV_OK){memset(property,0,sizeof(*property));return r;}
    command(c,1,i,length);c->slots[i].live=1;c->slots[i].serial=c->request;c->slots[i].property=*property;c->state=NXVK_BUSY;
    out->session=c->session;out->owner=c->owner;out->serial=c->request;out->slot=i;return NXV_MORE;
}
int nxvk_acquire(nxvk_cache *c,nxvk_ticket t,nxvk_lease *out,char path[1024],nxvg_property *property){
    slot *s;unsigned int i;size_t at;
    if(!out || !path || !property)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));path[0]=0;memset(property,0,sizeof(*property));
    s=find(c,t);if(!s || c->state==NXVK_RETIRING || c->state==NXVK_FAULT || s->discard)return NXV_STALE;
    if(!s->ready)return NXV_NOT_READY;
    for(i=0;i<NXVK_LEASES;++i)if(!c->leases[i].live)break;
    if(i==NXVK_LEASES || c->lease_serial==0xffffffffu)return NXV_LIMIT;
    c->leases[i].live=1;c->leases[i].serial=++c->lease_serial;c->leases[i].slot=t.slot;c->leases[i].ticket=t.serial;++s->holds;
    out->ticket=t;out->serial=c->lease_serial;strcpy(path,c->directory);at=strlen(path);memcpy(path+at,"/ictmp0000",11);path[at+8]=(char)('0'+t.slot/10);path[at+9]=(char)('0'+t.slot%10);*property=s->property;return NXV_OK;
}
int nxvk_release(nxvk_cache *c,nxvk_lease ref){unsigned int i;slot *s=find(c,ref.ticket);if(!s)return NXV_STALE;for(i=0;i<NXVK_LEASES;++i)if(c->leases[i].live && c->leases[i].serial==ref.serial && c->leases[i].slot==ref.ticket.slot && c->leases[i].ticket==ref.ticket.serial){c->leases[i].live=0;--s->holds;return NXV_OK;}return NXV_STALE;}
int nxvk_discard(nxvk_cache *c,nxvk_ticket t){slot *s=find(c,t);if(!s)return NXV_STALE;s->discard=1;return NXV_OK;}
void nxvk_retire(nxvk_cache *c,nxv_u64 session,nxv_u64 owner){unsigned int i;if(!c || c->state==NXVK_CLOSED || session!=c->session || owner!=c->owner)return;if(c->state!=NXVK_FAULT)c->state=NXVK_RETIRING;for(i=0;i<NXVK_SLOTS;++i)if(c->slots[i].live)c->slots[i].discard=1;}
static void schedule(nxvk_cache *c){unsigned int i;if(c->op || !c->hello || c->state==NXVK_FAULT || c->state==NXVK_CLOSED)return;for(i=0;i<NXVK_SLOTS;++i)if(c->slots[i].live && c->slots[i].ready && c->slots[i].discard && !c->slots[i].holds){command(c,2,i,0);return;}if(c->state==NXVK_RETIRING){for(i=0;i<NXVK_SLOTS;++i)if(c->slots[i].live)return;command(c,3,0,0);}}
int nxvk_poll(nxvk_cache *c,unsigned int units){
    unsigned int i;int r;ssize_t n;unsigned char extra;nxv_u32 status;
    if(!c || !units || units>8)return NXV_ARGUMENT;
    if(c->state==NXVK_CLOSED)return NXV_STALE;
    r=alive(c);if(r<0)fault(c,NXV_IO);else if(!r && c->state!=NXVK_FAULT && !(c->op==3 && c->tx==32))fault(c,NXV_IO);
    if(c->state==NXVK_FAULT){if(!r && !holds(c))close_transport(c);return c->status;}
    if(c->closing_ack){if(!r){if(c->exit_status){fault(c,NXV_IO);return c->status;}c->status=NXV_OK;close_transport(c);return NXV_OK;}return NXV_MORE;}
    schedule(c);
    for(i=0;i<units && c->op && c->tx<32+c->length;++i){const unsigned char *p;nxv_u32 size;if(c->tx<32){p=c->header+c->tx;size=32-c->tx;}else{p=c->blob+c->tx-32;size=32+c->length-c->tx;if(size>4096)size=4096;}n=send(c->out,p,size,MSG_NOSIGNAL);if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR))break;if(n<=0){fault(c,NXV_IO);return c->status;}c->tx+=(nxv_u32)n;}
    if(!c->hello || (c->op && c->tx==32+c->length)){
        if(c->rx<32){n=recv(c->in,c->reply+c->rx,32-c->rx,0);
        if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR))return NXV_MORE;
        if(n<=0){fault(c,NXV_IO);return c->status;}c->rx+=(nxv_u32)n;if(c->rx<32)return NXV_MORE;}
        status=u32(c->reply+20);
        if(u32(c->reply)!=ACK || u32(c->reply+4)!=1 || u32(c->reply+8)!=c->op || u32(c->reply+12)!=(c->op?c->request:0) || u32(c->reply+16)!=(c->op?c->index:0) || status || u32(c->reply+24)!=(nxv_u32)c->session || u32(c->reply+28)!=(nxv_u32)(c->session>>32)){fault(c,NXV_CORRUPT);return c->status;}
        n=recv(c->in,&extra,1,0);if(n<0 && errno==EINTR)return NXV_MORE;if(n>0 || (n==0 && c->op!=3) || (n<0 && errno!=EAGAIN && errno!=EWOULDBLOCK)){fault(c,NXV_CORRUPT);return c->status;}
        r=alive(c);if(r<0 || (!r && c->op!=3)){fault(c,NXV_IO);return c->status;}
        if(!c->op)c->hello=1;
        if(c->op==1)c->slots[c->index].ready=1;
        else if(c->op==2)memset(&c->slots[c->index],0,sizeof(slot));
        else if(c->op==3){c->closing_ack=1;if(!r){if(c->exit_status){fault(c,NXV_IO);return c->status;}c->status=NXV_OK;close_transport(c);return NXV_OK;}return NXV_MORE;}
        c->op=c->rx=0;if(c->state!=NXVK_RETIRING)c->state=NXVK_READY;c->status=NXV_OK;
    }
    return NXV_MORE;
}
int nxvk_state(const nxvk_cache *c,int *status,unsigned int *reaps,int *orphaned){if(!c)return NXVK_FAULT;if(status)*status=c->status;if(reaps)*reaps=c->reaps;if(orphaned)*orphaned=c->orphaned;return c->state;}
