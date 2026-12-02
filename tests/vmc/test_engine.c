/* SPDX-License-Identifier: MIT. Actual engine adapter, mocked Sony entry functions. */
#define _GNU_SOURCE 1
#include "nexus_vmc_engine.h"
#include "nexus_vmc.h"
#include "engine_addresses.h"
#include <assert.h>
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
static unsigned char *script,*program,*amx,*data,*object;
static void *userdata;static void (*destroy_callback)(void *);
static int priors,frames,callbacks,closed_reads,destroyed,ccc_calls,date_calls,raised;
static char current_path[1024];
static unsigned int word(const void *p){unsigned int n;memcpy(&n,p,4);return n;}
static void set(void *p,unsigned int n){memcpy(p,&n,4);}
static void packed(unsigned int at,const char *s){unsigned int i,k,n=(unsigned int)strlen(s),w;for(i=0;i<n/4+1;++i){w=0;for(k=0;k<4;++k)if(i*4+k<n)w|=(unsigned int)(unsigned char)s[i*4+k]<<(24-k*8);set(data+at+i*4,w);}}
static void unpack(unsigned int at,char *s,unsigned int max){unsigned int i,w;for(i=0;i<max;++i){w=word(data+at+(i/4)*4);s[i]=(char)((w>>(24-(i%4)*8))&255);if(!s[i])return;}assert(0);}
int nxve_amx_userdata(void *vm,unsigned int tag,void **out){assert(vm==amx);if(tag==0x52435350)*out=script;else {assert(tag==0x4a424f48);*out=(void *)50;}return 0;}
int nxve_amx_addr(void *vm,int at,int **out){assert(vm==amx);if(at<0 || (at>= (int)word(amx+24) && at<(int)word(amx+32)) || at>=(int)word(amx+36))return 5;*out=(int *)(data+at);return 0;}
int nxve_amx_raise(void *vm,int error){assert(vm==amx);raised=error;return 0;}
int nxve_amx_allot(void *vm,int cells,int *at,int **out){unsigned int heap=word(amx+24);assert(vm==amx);if(cells<=0 || heap+(unsigned int)cells*4+64>=word(amx+32))return 16;*at=(int)heap;*out=(int *)(data+heap);set(amx+24,heap+(unsigned int)cells*4);return 0;}
int nxve_amx_release(void *vm,int at){assert(vm==amx && at>=0);set(amx+24,(unsigned int)at);return 0;}
void *nxve_script_get(void *s,unsigned int tag){assert(s==script && tag==0x4e58564d);return userdata;}
void *nxve_script_set(void *s,unsigned int tag,void *p){void *old=userdata;assert(s==script && tag==0x4e58564d);userdata=p;return old;}
void *nxve_script_del(void *s,unsigned int tag){void *old=userdata;assert(s==script && tag==0x4e58564d);userdata=0;return old;}
void nxve_script_callback(void *s,int type,unsigned int tag,void (*fn)(void *)){assert(s==script && type==1 && tag==0x4e58564d);++callbacks;destroy_callback=fn;}
void nxve_prior_runall(void){++frames;}
void *nxve_object(int id){return id==50?object:0;}
void *nxve_graph(void){return &frames;}
int nxve_reload_run(void *p,void *graph){assert(p==object && graph==&frames && !current_path[0]);set(object+0x32c,0xffffffffu);set(object+0x330,0);++closed_reads;return 0;}
int nxve_prior_option(void *vm,const int *p){assert(vm==amx && p[0]==12 && p[1]==50 && p[2]==0x46494c45);unpack((unsigned int)p[3],current_path,sizeof(current_path));set(object+0x330,current_path[0]?1u:0u);if(current_path[0])set(object+0x32c,77);return 1;}
void nxve_prior_destructor(void *p,int deleting){assert(p==object && deleting==3);++destroyed;set(object+0x32c,0xffffffffu);set(object+0x330,0);assert(!mprotect(object,4096,PROT_NONE));}
int nxve_ccc(unsigned char *out,int cap,const unsigned char *in){unsigned int i=0;assert(cap==256);++ccc_calls;if(in[0]==0x82 && in[1]==0xa0){memcpy(out,"\xe3\x81\x82",4);return 1;}while(in[i]){out[i]=in[i];++i;}out[i]=0;return (int)i;}
long long nxve_t2c(int y,int m,int d,int h,int n,int s){assert(y==2026 && m==11 && d>0 && h>=0 && n>=0 && s>=0);++date_calls;return 111;}
long long nxve_local(long long t){assert(t==111);++date_calls;return 222;}
long long nxve_clip(long long t){assert(t==222);++date_calls;return 333;}
void nxve_c2t(long long t,int *y,int *m,int *d,int *h,int *n,int *s){assert(t==333);++date_calls;*y=2026;*m=11;*d=25;*h=1;*n=2;*s=3;}
void *nxve_dlsym(void *handle,const char *name){return dlsym(handle,name);}
#define PRIOR(n) int nxve_prior_op_##n(void *vm,const int *p){assert(vm==amx && p);++priors;return 1234;}
PRIOR(1) PRIOR(2) PRIOR(3) PRIOR(4) PRIOR(5) PRIOR(6) PRIOR(7) PRIOR(8) PRIOR(9) PRIOR(10) PRIOR(11) PRIOR(12)
PRIOR(101) PRIOR(102) PRIOR(103) PRIOR(104) PRIOR(105) PRIOR(106)
extern int nxve_dat_get(void *,int *),nxve_dat_sync(void *,int *),nxve_icon_load(void *,int *),nxve_icon_sync(void *,int *),nxve_information(void *,int *),nxve_info_sync(void *,int *),nxve_info_data(void *,int *);
static int *args(const int *values,unsigned int n){int *p=(int *)(data+14336);memcpy(p,values,n*4);return p;}
int main(int argc,char **argv){unsigned int i,groups=0;int token,japanese,raw,*p;char title[256],saved[1024];unsigned char *region;struct rlimit limit;
    assert(argc==6);japanese=!strcmp(argv[5],"jp");limit.rlim_cur=limit.rlim_max=1024;assert(!setrlimit(RLIMIT_NOFILE,&limit));
    region=mmap(0,65536,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);assert(region!=MAP_FAILED && (unsigned long)region<0x7fff0000);
    script=region;amx=script+8;program=region+4096;data=program+512;object=region+49152;
    set(amx,(unsigned int)(unsigned long)program);set(script+0x80,(unsigned int)(unsigned long)program);set(script+0x84,32768);set(program+16,512);
    set(amx+24,12288);set(amx+32,14336);set(amx+36,16384);set(object+16,NXVE_ICON_VTABLE+8);set(object+0x32c,0xffffffffu);
    nxve_run_all();assert(frames==1 && nxve_phase()==0);p=args((int[]){0},1);assert(nxve_dat_sync(amx,p)==1234 && priors==1);++groups;
    assert(nxve_activate(argv[1],argv[3],argv[2],argv[4])==NXV_MORE);assert(nxve_bind_page(amx,NXVE_THUMB,0)==NXV_MORE && callbacks==1 && destroy_callback);
    for(i=0;i<8000 && nxve_phase()==1;++i){nxve_run_all();usleep(1000);}assert(nxve_phase()==2 && userdata);++groups;
    p=args((int[]){16,0,2,0,64},5);assert(nxve_dat_get(amx,p)==0);unpack(0,title,sizeof(title));assert(!strcmp(title,"nexus-vmc:0000000000000001/00000000"));++groups;
    set(script+0x80,0);assert(nxve_dat_get(amx,p)==-1 && raised==5);set(script+0x80,(unsigned int)(unsigned long)program);++groups;
    p=args((int[]){24,17,0,1024,1,1,1},7);assert(nxve_icon_load(amx,p)==0);token=(int)word(data+1024);
    for(i=0;i<8000;++i){nxve_run_all();p=args((int[]){28,token,2048,2052,3072,4096,256,256},8);if(nxve_icon_sync(amx,p)==1)break;usleep(1000);}assert(i<8000);unpack(3072,title,sizeof(title));assert(!strcmp(title,japanese?"\xe3\x81\x82":"Nexus Synthetic Save") && !word(data+2048) && !word(data+2052));++groups;
    packed(0,"/opt0/cache/ictmp0017");p=args((int[]){12,50,0x46494c45,0},4);assert(nxve_set_option(amx,p)==1 && strstr(current_path,"/nxv-") && !access(current_path,F_OK));strcpy(saved,current_path);assert(word(amx+24)==12288);++groups;
    assert(nxve_set_option(amx,p)==1 && closed_reads==1 && !access(saved,F_OK));++groups;
    packed(0,"nexus-vmc:0000000000000001/00000000");assert(nxve_information(amx,args((int[]){8,0,1028},3))==0);token=(int)word(data+1028);
    for(i=0;i<8000;++i){nxve_run_all();if(nxve_info_sync(amx,args((int[]){12,2048,2052,token},4))==1)break;usleep(1000);}assert(i<8000);
    p=args((int[]){76,token,4096,5120,2048,6144,7168,2052,2056,2060,2064,2068,2072,2076,2080,2084,256,256,256,256},20);
    assert(nxve_info_data(amx,p)==0 && date_calls==4 && word(data+2060)==2026 && word(data+2080)==3);++groups;
    nxve_retire();assert(nxve_phase()==3 && !userdata);for(i=0;i<50;++i){nxve_run_all();usleep(1000);}assert(nxve_phase()==3 && !access(saved,F_OK));++groups;
    nxve_icon_destructor(object,3);assert(destroyed==1);for(i=0;i<8000 && nxve_phase();++i){nxve_run_all();usleep(1000);}assert(nxve_phase()==0 && access(saved,F_OK));++groups;
    destroy_callback(amx);assert(!userdata && callbacks==1 && priors==1 && ccc_calls>0);errno=0;assert(waitpid(-1,&raw,WNOHANG)==-1 && errno==ECHILD);++groups;
    assert(!munmap(region,65536));printf("{\"groups\":%u,\"japanese_title\":%s,\"source_and_cache_retired\":true,\"original_renderer_executed\":false,\"original_timezone_executed\":false}\n",groups,japanese?"true":"false");return 0;
}
