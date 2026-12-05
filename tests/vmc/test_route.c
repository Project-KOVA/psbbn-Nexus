/* SPDX-License-Identifier: MIT. Route contracts with pinned VM data and mocked natives. */
#define main engine_entry_test
#define nxve_script_get base_get
#define nxve_script_set base_set
#define nxve_script_del base_del
#define nxve_script_callback base_callback
#define nxve_prior_op_2 base_num
#define nxve_dlsym base_dlsym
#include "test_engine.c"
#undef main
#undef nxve_script_get
#undef nxve_script_set
#undef nxve_script_del
#undef nxve_script_callback
#undef nxve_prior_op_2
#undef nxve_dlsym
#include "nexus_vmc_create_preview.h"
#include "nexus_vmc_create_console.h"
#include "nexus_vmc_route.h"
#include "route_addresses.h"
#include <signal.h>
#include <sys/resource.h>
#include <sys/syscall.h>

static void *route_data;
static void (*route_callback)(void *);
static const char *marker;
static char variables[6][256],loaded_url[256],loaded_args[256],radio_args[288];
static int stock_open,incoming[3],cursor,sends,sent[7],disc_status;
static const char *const keys[]={"BrowserAlbumMode","BrowserAlbumNo","BrowserJumpFrom","BrowserHDDURL","BrowserHDDNAME","BrowserHDDNo"};
static unsigned char *arena;
static int preview_capability, console_capability, fixed_capability;
static int simulate_creation_worker;
static char creation_label[96];

extern void *nxve_runtime_address(unsigned int);

static int preview_access(const char *path,int mode){
    assert(mode==R_OK);
    if(!strcmp(path,NXVC_FIXED_ENABLED))return fixed_capability?0:-1;
    if(!strcmp(path,NXVC_CREATE_ENABLED)){
        return console_capability?0:-1;
    }
    assert(!strcmp(path,NXVP_CREATE_CAP));
    return preview_capability?0:-1;
}

void *nxve_dlsym(void *handle,const char *name){
    return !strcmp(name,"access")?(void *)preview_access:base_dlsym(handle,name);
}
int execve(const char *path,char *const args[],char *const env[]){
    if(simulate_creation_worker && !strcmp(path,NXVP_CREATE_HELPER)){
        const unsigned char steps[]={NXVC_STEP_DEVICE,NXVC_STEP_LAYOUT,NXVC_STEP_ATA};
        if(write(STDOUT_FILENO,steps,sizeof(steps))!=(ssize_t)sizeof(steps))_exit(99);
        _exit(6);
    }
    return (int)syscall(SYS_execve,path,args,env);
}

void *nxve_script_get(void *s,unsigned int tag){return tag==0x4e585652u?route_data:base_get(s,tag);}
void *nxve_script_set(void *s,unsigned int tag,void *p){void *old=route_data;if(tag!=0x4e585652u)return base_set(s,tag,p);route_data=p;return old;}
void *nxve_script_del(void *s,unsigned int tag){return nxve_script_set(s,tag,0);}
void nxve_script_callback(void *s,int type,unsigned int tag,void (*fn)(void *)){if(tag==0x4e585652u)route_callback=fn;else base_callback(s,type,tag,fn);}
void *nxvr_hook_get(void *obj,unsigned int tag){(void)obj;(void)tag;return 0;}
int nxvr_prior_open(void *vm,const int *p){assert(vm==amx && p[0]==12);++stock_open;return 0;}
int nxvr_prior_arg(void *vm,const int *p){char key[256];assert(vm==amx);unpack((unsigned int)p[1],key,sizeof(key));assert(!strcmp(key,"nexus_vmc"));if(!marker)return 0;packed((unsigned int)p[2],marker);return 1;}
static int key_index(int at){char key[256];int i;unpack((unsigned int)at,key,sizeof(key));for(i=0;i<6;++i)if(!strcmp(key,keys[i]))return i;assert(0);return -1;}
int nxvr_prior_aval_get(void *vm,const int *p){assert(vm==amx);packed((unsigned int)p[3],variables[key_index(p[1])]);return 0;}
int nxvr_prior_aval_set(void *vm,const int *p){assert(vm==amx);unpack((unsigned int)p[2],variables[key_index(p[1])],256);return 0;}
int nxvr_prior_xml(void *vm,const int *p){assert(vm==amx && p[0]==16);unpack((unsigned int)p[1],loaded_url,256);unpack((unsigned int)p[3],loaded_args,256);return 0;}
int nxvr_prior_attach(void *vm,const int *p){assert(vm==amx && p[0]==16);unpack((unsigned int)p[4],radio_args,sizeof(radio_args));return 0;}
int nxvr_prior_recv(void *vm,const int *p){int i;assert(vm==amx && p[0]==20);for(i=0;i<3;++i)set(data+p[i+1],(unsigned int)incoming[i]);return 1;}
int nxvr_prior_send(void *vm,const int *p){assert(vm==amx && p[0]==24);memcpy(sent,p,sizeof(sent));++sends;return 0;}
int nxvr_prior_send_str(void *vm,const int *p){
    char asset[64];
    assert(vm==amx && p[0]==12 && p[2]==0x45444344 && p[3]==7352);
    unpack((unsigned int)p[3],asset,sizeof(asset));
    assert(!strcmp(asset,"file:/opt0/bn/data/tex/default_icon/Virtual_MemoryCard.tm2"));
    memset(sent,0,sizeof(sent));memcpy(sent,p,4*sizeof(*sent));++sends;return 0;
}
int nxvr_prior_get_pub(void *vm,const int *p){
    assert(vm==amx && p[0]==8 && p[1]==17);
    if(p[2]==0x334)return disc_status;
    assert(p[2]==5580 || p[2]==5964);return cursor;
}
int nxvr_status_native(unsigned int entry,void *vm,const int *p){
    assert(vm==amx);
    switch(entry){
    case 0x4c2bd8: return 30;
    case 0x4c3260: assert(p[1]==30);return 31;
    case 0x4cb648: return 1;
    case 0x4c81f0: assert(p[1]==31 && p[2]==0x38465455);unpack((unsigned int)p[3],creation_label,sizeof(creation_label));return 1;
    case 0x4c2cb8: case 0x4c51e8: case 0x4c5f38: case 0x4c7440: case 0x4c7b30:
        assert(p[1]==31);return 1;
    default: assert(0);return 0;
    }
}
int nxvr_prior_set_pub(void *vm,const int *p){assert(vm==amx && p[0]==12 && p[1]==17 && (p[2]==5572 || p[2]==5580 || p[2]==7304));cursor=p[3];return 0;}
int nxvr_prior_free(void *vm,const int *p){(void)vm;(void)p;return 1234;}
int nxve_prior_op_2(void *vm,const int *p){assert(vm==amx && p[0]==0);return 2;}
extern int nxvr_copy(void *,int *);
extern int nxvr_delete(void *,int *);

static int *params(const int *values,unsigned int count){int *p=(int *)(data+word(amx+32));memcpy(p,values,count*4);return p;}
static void page(const char *path,const char *kind){
    FILE *f;unsigned int size,dat;
    if(route_callback)route_callback(amx);
    if(destroy_callback)destroy_callback(amx);
    route_callback=destroy_callback=0;marker=kind;
    memset(arena,0,262144);script=arena;amx=script+8;program=arena+4096;
    f=fopen(path,"rb");assert(f);size=(unsigned int)fread(program,1,220000,f);assert(!fclose(f) && size==word(program+24));
    dat=word(program+16);data=program+dat;
    set(amx,(unsigned int)(unsigned long)program);set(script+0x80,(unsigned int)(unsigned long)program);
    set(script+0x84,size);set(amx+24,word(program+20)-dat);
    set(amx+36,size-dat-4);set(amx+32,word(amx+36)-2048);
    /* In the real VM the opcodes have already been relocated here. */
    set(program+word(program+12),0x78787878);
}
static int open_list(unsigned int pc,const char *path){set(amx+16,pc);packed(8192,path);return nxvr_dat_open(amx,params((int[]){12,0,8192,7},4));}
static void xml(unsigned int pc,const char *url,const char *arg){set(amx+16,pc);packed(8000,url);packed(8200,"");packed(8256,arg);assert(nxvr_xml_load(amx,params((int[]){16,8000,8200,8256,0},5))==0);}
static void attach(void){set(amx+16,0xe858);packed(8000,"radio_button_v");packed(8200,"btn0 = Memory Card ; btn1 = Folder ; interval = 38");assert(nxvr_attach(amx,params((int[]){16,17,272,8000,8200},5))==0);}
static void receive(int event,int item,int action){
    unsigned int stack=word(amx+32);
    set(amx+16,0x9c54);set(amx+20,stack+1100);
    set(amx+28,word(program+20)-word(program+16)); /* hlw is the initial heap, not frm. */
    set(data+stack+32,17);
    set(data+stack+40,17);
    incoming[0]=event;incoming[1]=item;incoming[2]=action;
    assert(nxvr_recv(amx,params((int[]){20,8000,8004,8008,8012,8016},6))==1);
}
static void create_action(const char *browser,int ps1,const char *status){
    char value[256];
    page(browser,"cards");attach();
    strcpy(variables[3],ps1?"nexus-vmc:create-ps1":"nexus-vmc:create");
    xml(0xb4a4,"browser_thumb.xml","device = HDD;");
    assert(strstr(loaded_args,"nexus_vmc=create"));
    page(browser,"create");
    set(amx+16,0xec38);
    assert(nxvr_send(amx,params((int[]){24,17,0x00584554,9,0,0,0},7))==0 && sent[0]==12);
    attach();
    assert(!strcmp(radio_args,ps1?"btn0 = Create Shared PS1 Pair ; interval = 38":
                                  "btn0 = Create New Virtual MC ; interval = 38"));
    assert(open_list(0x857c,"pfs:/__common")==0);
    assert(nxvr_dat_sync(amx,params((int[]){0},1))==0);
    nxvr_run_all();
    assert(nxvr_dat_sync(amx,params((int[]){0},1))==1);
    assert(nxvr_dat_get(amx,params((int[]){16,0,1,8500,64},5))==0);
    unpack(8500,value,sizeof(value));assert(!strcmp(value,status));
    xml(0xc8dc,"browser.xml","");assert(strstr(loaded_args,"nexus_vmc=cards"));
}

static void create_in_picker(const char *browser,int ps1,const char *result){
    page(browser,"cards");attach();
    assert(open_list(0x857c,"pfs:/__common")==0);
    assert(nxvr_dat_sync(amx,params((int[]){0},1))==1);
    strcpy(loaded_url,"picker stays open");
    cursor=0;
    receive(0x48535550,0,0x54475252); /* PUSH, RRGT on the original view row. */
    assert(word(data+8000)==0x48535550);
    cursor=ps1?2:1;
    receive(0x48535550,0,0x54475252);
    assert(word(data+8000)==0 && !strcmp(creation_label,ps1?"Creating shared PS1 cards...":"Creating 64 MiB card..."));
    receive(0x48535550,0,0x4e574452); /* Back while the creator is queued. */
    assert(word(data+8000)==0);
    nxvr_run_all();
    assert(!strcmp(creation_label,result) && !strcmp(loaded_url,"picker stays open"));
    assert(nxvr_dat_sync(amx,params((int[]){0},1))==1);
    receive(0x48535550,0,0x4e574452);
    assert(word(data+8000)==0x48535550);
}
static void create_failure_stage(const char *browser){
    struct rlimit prior,small;
    int i;
    assert(!getrlimit(RLIMIT_NOFILE,&prior));
    small=prior;small.rlim_cur=32;assert(!setrlimit(RLIMIT_NOFILE,&small));
    simulate_creation_worker=1;console_capability=1;
    page(browser,"cards");attach();
    assert(open_list(0x857c,"pfs:/__common")==0);
    cursor=1;receive(0x48535550,0,0x54475252);
    for(i=0;i<1000 && strcmp(creation_label,"Card Creation Failed / Flushing ATA cache");++i){
        nxvr_run_all();usleep(1000);
    }
    assert(i<1000);
    simulate_creation_worker=0;console_capability=0;
    assert(!setrlimit(RLIMIT_NOFILE,&prior));
}
static void automatic_disc(const char *top)
{
    int *args;
    page(top,0);
    args=params((int[]){8,17,0x334},3);
    set(amx+16,0x20bc);
    for(disc_status=0;disc_status<=255;++disc_status)
        assert(nxvr_get_pub(amx,args)==(disc_status>=16 && disc_status<=20?0:disc_status));
    disc_status=20;
    set(amx+16,0x20b4);
    assert(nxvr_get_pub(amx,args)==20);
    set(amx+16,0x20bc);
    set(program+28,0x124);
    assert(nxvr_get_pub(amx,args)==20);
    puts("Top Menu media check passed: game disc statuses suppressed only at the automatic call.");
}
int main(int argc,char **argv){
    char value[256];int i;
    assert(argc==3 || argc==4);arena=mmap(0,262144,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    assert(arena!=MAP_FAILED);
    if(argc==4 && !strcmp(argv[3],"--fixed")){
        static const char *const labels[]={"PS2 Memory Card 1","PS2 Memory Card 2","PS1 Memory Card 1","PS1 Memory Card 2"};
        fixed_capability=1;
        page(argv[1],"cards");
        nxvr_run_all();
        assert(open_list(0x857c,"pfs:/__common")==0);
        assert(nxvr_dat_num(amx,params((int[]){0},1))==4);
        for(i=0;i<4;++i){
            assert(nxvr_dat_get(amx,params((int[]){16,i,1,8500,64},5))==0);
            unpack(8500,value,sizeof(value));assert(!strcmp(value,labels[i]));
        }
        assert(nxvr_delete(amx,params((int[]){8,0,0},3))==-9);
        strcpy(variables[3],"nexus-vmc:card/00000003");
        xml(0xb4a4,"browser_thumb.xml","device = HDD;");
        assert(strstr(loaded_url,"nexus-vmc-fixed-grid.xml"));
        page(argv[2],"grid");
        assert(open_list(0x24bc,"pfs:/__common")==0);
        assert(nxvr_dat_get(amx,params((int[]){16,0,1,8500,64},5))==0);
        unpack(8500,value,sizeof(value));assert(!strcmp(value,labels[3]));
        assert(!munmap(arena,262144));
        puts("Fixed route checks passed: four permanent slots, card deletion blocked, PS1 grid routing.");
        return 0;
    }
    page(argv[1],0);
    attach();assert(!strcmp(radio_args,"btn0 = Memory Card ; btn1 = Virtual MC ; btn2 = Folder ; interval = 38"));
    set(amx+16,0xe9b8);assert(nxvr_send(amx,params((int[]){24,17,0x4b53414d,0,3,0,0},7))==0 && sends==2 && sent[3]==1 && sent[4]==3);
    set(amx+16,0x97bc);assert(nxvr_set_pub(amx,params((int[]){12,17,5572,1},4))==0 && cursor==2);
    assert(open_list(0x857c,"pfs:/__common")==0 && stock_open==1 && route_data);
    assert(nxvr_dat_num(amx,params((int[]){0},1))==2);
    assert(nxvr_dat_get(amx,params((int[]){16,0,2,8500,64},5))==1234);
    xml(0xb804,"browser_thumb.xml","device = MC;");assert(!strcmp(loaded_args,"device = MC;"));
    xml(0xb4a4,"browser_thumb.xml","device = HDD;");
    assert(!strcmp(loaded_url,"browser_thumb.xml") && !strcmp(loaded_args,"device = HDD;"));
    receive(0x474e4843,0,0);assert(word(data+8000)==0x474e4843 && word(data+8004)==0);
    receive(0x474e4843,2,0);assert(word(data+8000)==0x474e4843 && word(data+8004)==1);
    receive(0x48535550,0,0x00505552);assert(word(data+8000)==0x48535550);
    cursor=1;receive(0x48535550,1,0x00505552);assert(word(data+8000)==0);
    set(amx+16,0xec38);assert(nxvr_send(amx,params((int[]){24,17,0x00584554,9,0,0,0},7))==0 && sent[3]==9);
    xml(0xc8dc,"../top.xml","");assert(!strcmp(loaded_url,"../top.xml"));
    strcpy(variables[1],"8");strcpy(variables[2],"album");strcpy(variables[3],"pfs:/__common/original");
    receive(0x474e4843,1,0);assert(word(data+8000)==0x48535550 && word(data+8008)==0x4e574452);
    xml(0xc8dc,"../top.xml","");
    assert(strstr(loaded_url,"nexus-vmc-cards.xml") && strstr(loaded_args,"nexus_vmc=cards") && !strcmp(variables[1],"0"));
    page(argv[1],"cards");attach();assert(!strcmp(radio_args,"btn0 = Virtual Memory Card ; interval = 38"));
    set(amx+16,0xec38);
    assert(nxvr_send(amx,params((int[]){24,17,0x00584554,9,0,0,0},7))==0 && sent[0]==12);
    receive(0x48535550,0,0x00505552);assert(word(data+8000)==0);
    receive(0x48535550,0,0x4e574452);assert(word(data+8000)==0x48535550);
    set(amx+16,0xeb78);assert(nxvr_set_pub(amx,params((int[]){12,17,7304,12288},4))==0 && cursor==8192);
    set(amx+16,0x97bc);assert(nxvr_set_pub(amx,params((int[]){12,17,5572,1},4))==0 && cursor==0);
    assert(open_list(0x857c,"pfs:/__common")==0 && stock_open==1);
    assert(nxvr_dat_sync(amx,params((int[]){0},1))==1 &&
           nxvr_dat_num(amx,params((int[]){0},1))==2+NEXUS_PS1_VMC_PREVIEW);
    if(NEXUS_PS1_VMC_PREVIEW){
        assert(nxvr_dat_get(amx,params((int[]){16,2,1,8500,64},5))==0);
        unpack(8500,value,sizeof(value));assert(!strcmp(value,"Create Shared PS1 Pair"));
    }
    assert(nxvr_dat_get(amx,params((int[]){16,1,1,8500,64},5))==0);
    unpack(8500,value,sizeof(value));assert(!strcmp(value,"Create New Virtual MC"));
    assert(nxvr_dat_get(amx,params((int[]){16,0,1,8500,64},5))==0);
    unpack(8500,value,sizeof(value));assert(!strcmp(value,"Virtual Memory Card"));
    assert(nxvr_dat_get(amx,params((int[]){16,0,2,8500,64},5))==0);
    unpack(8500,value,sizeof(value));assert(!strcmp(value,"nexus-vmc:card/00000000"));
    assert(nxvr_copy(amx,params((int[]){16,0,0,0,0},5))==-9);
    strcpy(variables[3],value);xml(0xb4a4,"browser_thumb.xml","device = HDD;");
    assert(strstr(loaded_url,"nexus-vmc-grid.xml") && strstr(loaded_args,"nexus_vmc=grid"));
    page(argv[2],"grid");assert(open_list(0x24bc,"pfs:/__common")==0);
    assert(nxvr_dat_num(amx,params((int[]){0},1))==1);
    assert(nxvr_dat_close(amx,params((int[]){0},1))==0);
    assert(open_list(0x2d6c,"nexus-vmc:card/00000000")==0);
    assert(nxvr_dat_sync(amx,params((int[]){0},1))==0);
    xml(0xfc20,"file:/opt0/bn/script/utility/nexus-vmc-cards.xml","mode=ThumbReturn");
    assert(strstr(loaded_args,"nexus_vmc=cards") && !strcmp(variables[3],"nexus-vmc:card/00000000"));
    page(argv[1],"cards");assert(open_list(0x857c,"pfs:/__common")==0);
    xml(0xc8dc,"browser.xml","");assert(strstr(loaded_url,"/browser.xml") && !strcmp(loaded_args,"nexus_vmc=return;"));
    assert(!strcmp(variables[1],"8") && !strcmp(variables[3],"pfs:/__common/original"));
    for(i=0;i<4;++i)nxvr_run_all();
    assert(!nxve_phase() && frames==4);
    page(argv[1],0);assert(open_list(0x857c,"mc00:/")==0 && stock_open==2 && !route_data);
    page(argv[1],"return");attach();set(amx+16,0x97fc);
    assert(nxvr_set_pub(amx,params((int[]){12,17,5580,0},4))==0 && cursor==1);
    receive(0x53434f46,0x54474952,0);assert(word(data+8000)==0x48535550);
    assert(!nxve_runtime_address(0));
    create_in_picker(argv[1],0,"Card Creation Unavailable");
    if(NEXUS_PS1_VMC_PREVIEW)create_in_picker(argv[1],1,"PS1 Pair Creation Unavailable");
    create_action(argv[1],0,"Card Creation Unavailable");
    if(NEXUS_PS1_VMC_PREVIEW)create_action(argv[1],1,"PS1 Pair Creation Unavailable");
    assert(!nxve_runtime_address(0));
    /* The preview must initialize the cold bindings even when child startup is refused. */
    {
        struct sigaction ignore={0},prior;
        ignore.sa_handler=SIG_IGN;
        assert(!sigemptyset(&ignore.sa_mask) && !sigaction(SIGCHLD,&ignore,&prior));
        preview_capability=1;
        create_action(argv[1],0,"Could Not Start Card Creator");
        for(i=0;i<NXVE_MISSING_COUNT;++i)assert(nxve_runtime_address((unsigned int)i));
        preview_capability=0;
        console_capability=1;
        create_action(argv[1],0,"Could Not Start Card Creator");
        if(NEXUS_PS1_VMC_PREVIEW)create_action(argv[1],1,"Could Not Start Card Creator");
        assert(!sigaction(SIGCHLD,&prior,0));
    }
    create_failure_stage(argv[1]);
    if(argc==4)automatic_disc(argv[3]);
    assert(!munmap(arena,262144));
    puts("Route host checks passed: Browse, card picker, unavailable creation, cold worker bindings, Back and mutation guard.");
    return 0;
}
#ifndef NEXUS_PS1_VMC_PREVIEW
#define NEXUS_PS1_VMC_PREVIEW 0
#endif
