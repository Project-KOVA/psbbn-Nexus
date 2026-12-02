/* SPDX-License-Identifier: MIT. Extend the pinned v01 entry layer unchanged. */
#include "engine.c"
#include "nexus_vmc_route.h"
#include "nexus_vmc_create_preview.h"
#include "nexus_vmc_create_console.h"
#include "nexus_vmc_fixed.h"
#include "route_addresses.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#ifndef NEXUS_PS1_VMC_PREVIEW
#define NEXUS_PS1_VMC_PREVIEW 0
#endif
#define ROUTE_TAG 0x4e585652u
enum {ROOT=1,CARDS=2,SAVES=3,CHILD=4,CREATE=5};
enum {EDIT_IDLE,EDIT_CONFIRM,EDIT_QUEUED,EDIT_RUNNING};
enum {CREATE_RECOVERY_REQUIRED=2,CREATE_FAILED=6,CREATE_UNAVAILABLE=7,CREATE_START_FAILED=8};
enum { STATUS_DISP_2D=0x4c2bd8, STATUS_VALID=0x4c2cb8, STATUS_LABEL=0x4c3260,
       STATUS_SHOW=0x4c51e8, STATUS_POSITION=0x4c5f38, STATUS_COLOR=0x4c7440,
       STATUS_OPTION=0x4c7b30, STATUS_TEXT=0x4c81f0, STATUS_FONT=0x4cb648 };
extern int nxvr_status_native(unsigned int, void *, const int *);
typedef struct {
    void *amx,*script,*owner;
    int live,mode,list,radio,open_cards,restore_cursor,icon_token,icon_index;
    int status_label;
    unsigned char fallback[128],row_status[256];
} route_page;
static struct {
    route_page pages[12];int pending,load_error,have_root,have_cards,create_pid,create_status,create_requested;
    char root[6][256],cards[6][256];
    int create_ps1,create_fd,create_step,fixed_checked,fixed_provision,fixed_enabled,fixed_slot;
    route_page *create_page;
    route_page *edit_page;
    int edit_phase,edit_operation,edit_slot;
    char edit_name[33];
    const char *edit_result;
} route;
static const char *const state_keys[]={"BrowserAlbumMode","BrowserAlbumNo","BrowserJumpFrom","BrowserHDDURL","BrowserHDDNAME","BrowserHDDNo"};
static const char *const slot_labels[]={"PS2 Memory Card 1","PS2 Memory Card 2","PS1 Memory Card 1","PS1 Memory Card 2"};
static const char *const slot_urls[]={"nexus-vmc:card/00000000","nexus-vmc:card/00000001","nexus-vmc:card/00000002","nexus-vmc:card/00000003"};

static int fixed_slot(const char *url)
{
    int i;
    for(i=0;i<NXV_FIXED_COUNT;++i) if(!strcmp(slot_urls[i],url)) return i;
    return -1;
}

unsigned int nxvr_amx_frame(void *amx)
{
    return word((char *)amx+20);
}
static route_page *route_for(void *amx){unsigned int i;void *s=script(amx);route_page *p;if(!s)return 0;p=nxve_script_get(s,ROUTE_TAG);for(i=0;i<12;++i)if(p==&route.pages[i] && p->live && p->amx==amx && p->script==s)return p;return 0;}
static int identity(void *amx,unsigned int kind){
    const nxvr_signature *sig;nxva_bounds bounds;unsigned char *base;char text[40];
    if(kind>=4 || snapshot(0,amx,&bounds)!=NXV_OK)return 0;
    sig=&nxvr_scripts[kind];base=pointer(word(amx));
    if(word(base+12)!=sig->cod || word(base+16)!=sig->dat || word(base+20)!=sig->heap ||
       word(base+24)!=sig->top || word(base+28)!=sig->entry)return 0;
    return string(amx,(int)sig->offset,text,sizeof(text)) && !strcmp(text,sig->literal);
}
static void route_destroy(void *amx){
    route_page *p=route_for(amx);
    if(!p)return;
    if(route.create_page==p)route.create_page=0;
    if(route.edit_page==p){
        route.edit_page=0;
        if(route.edit_phase==EDIT_CONFIRM)route.edit_phase=EDIT_IDLE;
    }
    nxve_script_del(p->script,ROUTE_TAG);p->live=0;
    if(p->mode==SAVES){route.pending=0;nxve_retire();}
}
static route_page *route_bind(void *amx,int mode,void *owner){unsigned int i;route_page *p=route_for(amx);void *s;if(p)return p;s=script(amx);if(!s || nxve_script_get(s,ROUTE_TAG))return 0;for(i=0;i<12;++i)if(!route.pages[i].live)break;if(i==12)return 0;p=&route.pages[i];memset(p,0,sizeof(*p));p->amx=amx;p->script=s;p->owner=owner?owner:amx;p->mode=mode;p->live=1;nxve_script_set(s,ROUTE_TAG,p);nxve_script_callback(s,1,ROUTE_TAG,route_destroy);return p;}
static int argument(void *amx,const char *key,char value[256]){int at,*p,r;unsigned int offset;if(nxve_amx_allot(amx,80,&at,&p))return 0;literal(p,key);offset=16;memset(p+offset,0,256);{int args[4]={12,at,at+(int)offset*4,64};r=nxvr_prior_arg(amx,args);}if(r!=1 || !string(amx,at+(int)offset*4,value,256))value[0]=0;nxve_amx_release(amx,at);return r==1;}
static int variable(void *amx,const char *key,char value[256],int writing){int at,*p,r;if(nxve_amx_allot(amx,80,&at,&p))return -1;literal(p,key);memset(p+16,0,256);if(writing)literal(p+16,value);if(writing){int a[3]={8,at,at+64};r=nxvr_prior_aval_set(amx,a);}else {int a[5]={16,at,0,at+64,64};r=nxvr_prior_aval_get(amx,a);if(r || !string(amx,at+64,value,256))value[0]=0;}nxve_amx_release(amx,at);return r;}
static void save_state(void *amx,char values[6][256]){unsigned int i;for(i=0;i<6;++i)variable(amx,state_keys[i],values[i],0);}
static void restore_state(void *amx,char values[6][256]){unsigned int i;for(i=0;i<6;++i)variable(amx,state_keys[i],values[i],1);}
static int output_field(void *amx,const int *p,const nxvg_value *value){int *dest;unsigned int n;if(p[4]<=0 || !vm_span(amx,p[3],(unsigned int)p[4],&dest)){nxve_amx_raise(amx,5);return -1;}if(!value->is_text){memcpy(dest,&value->number,4);return 0;}n=(unsigned int)strlen(value->text);if(n>=(unsigned int)p[4]*4)return -1;literal(dest,value->text);return 0;}
static const char *creation_result(void){
        const char *const messages[]={"64 MiB Card Created","64 MiB Card Already Exists","Card Setup Needs Recovery",
            "Card Creation Canceled","Blank Card Unavailable","Not Enough Space","Card Creation Failed",
            "Card Creation Unavailable","Could Not Start Card Creator"};
        const char *const ps1_messages[]={"Shared PS1 Pair Created","Shared PS1 Pair Already Exists","PS1 Pair Setup Needs Recovery",
            "PS1 Pair Creation Canceled","Blank PS1 Card Unavailable","Not Enough Space","PS1 Pair Creation Failed",
            "PS1 Pair Creation Unavailable","Could Not Start Card Creator"};
        int status=route.create_status>=0 && route.create_status<=CREATE_START_FAILED?route.create_status:CREATE_FAILED;
        return route.create_ps1?ps1_messages[status]:messages[status];
}
static const char *const creation_steps[NXVC_STEP_COUNT]={
    "", "Checking creator capability", "Checking HDD locks", "Opening internal HDD",
    "Checking APA and exFAT layout", "Syncing dashboard and HDD", "Flushing ATA cache",
    "Verifying blank card template", "Preparing card data", "Sealing recovery journal",
    "Checking recovery journal", "Writing card data", "Publishing card files",
    "Verifying card readback", "Checking exFAT volume"
};
static int static_row(void *amx,int *p,int mode){
    nxvg_value value;const char *title="Virtual Memory Card",*locator="nexus-vmc:card/00000000";
    if(p[1]<0 || p[2]<0 || p[2]>8)return -1;
    if(route.fixed_enabled && (mode==CARDS || mode==SAVES)){
        int slot=mode==CARDS?p[1]:route.fixed_slot;
        if(slot<0 || slot>=NXV_FIXED_COUNT)return -1;
        title=slot_labels[slot];locator=slot_urls[slot];
    }else if(mode==CREATE){
        title=creation_result();
        locator="nexus-vmc:status";
    }else if(mode==CARDS && p[1]==1){title="Create New Virtual MC";locator="nexus-vmc:create";}
    else if(mode==CARDS && p[1]==2){title="Create Shared PS1 Pair";locator="nexus-vmc:create-ps1";}
    if(nxvg_static_field(title,locator,(unsigned int)p[2],&value)!=NXV_OK)return -1;
    return output_field(amx,p,&value);
}
static int bind_save(route_page *p){if(page_for(p->amx))return 1;if(nxve_phase()!=1 && nxve_phase()!=2)return 0;return nxve_bind_page(p->amx,NXVE_THUMB,0)>=0;}
int nxvr_dat_open(void *amx,int *p){char path[256],marker[256];route_page *r=route_for(amx);unsigned int n=parameters(amx,p),pc;
    if(n<3 || (p[0]!=8 && p[0]!=12) || n<(unsigned int)p[0]/4+1)return -1;
    pc=word((char *)amx+16);
    if(!string(amx,p[2],path,sizeof(path)))return r?-1:nxvr_prior_open(amx,p);
    if(pc==0x857c && p[1]==0 && !strcmp(path,"pfs:/__common") &&
       (r?(r->mode==CARDS || r->mode==CREATE):identity(amx,0) && argument(amx,"nexus_vmc",marker) &&
              (!strcmp(marker,"cards") || !strcmp(marker,"create")))){
        if(!r)r=route_bind(amx,!strcmp(marker,"create")?CREATE:CARDS,0);
        if(!r)return -1;
        r->list=1;
        return 0;
    }
    if((pc==0x24bc || pc==0x2d6c) && identity(amx,1) && argument(amx,"nexus_vmc",marker) && !strcmp(marker,"grid") && p[1]==0){
        if(strcmp(path,"pfs:/__common") && strcmp(path,slot_urls[route.fixed_slot]))return -1;
        if(!r)r=route_bind(amx,SAVES,0);
        if(!r || r->mode!=SAVES)return -1;
        r->list=!strcmp(path,"pfs:/__common")?1:2;
        if(!nxve_phase() && !route.load_error)route.pending=1;
        bind_save(r);return 0;
    }
    if(!strncmp(path,"nexus-vmc:",10) || (r && r->mode!=ROOT))return -1;
    if(r)r->list=0;
    return nxvr_prior_open(amx,p);
}
static int data_call(int op,void *amx,int *p){route_page *r=route_for(amx);unsigned int n=parameters(amx,p);
    if(!r || !r->list)return nxve_data_entry(op,amx,p);
    if(!n || p[0]!=(op==NXVA_GET || op==NXVA_UPDATE?16:0) || n<(unsigned int)p[0]/4+1){nxve_amx_raise(amx,25);return -1;}
    if(op==NXVA_CLOSE){r->list=0;return 0;}
    if(r->mode==CARDS || r->mode==CREATE || (r->mode==SAVES && r->list==1)){
        int count=r->mode==CARDS?(route.fixed_enabled?NXV_FIXED_COUNT:2+NEXUS_PS1_VMC_PREVIEW):1;
        if(op==NXVA_SYNC)return r->mode!=CREATE || (!route.create_requested && !route.create_pid);
        if(op==NXVA_NUM)return count;
        if(op==NXVA_FIELDS)return 9;
        if(op==NXVA_GET && p[1]>=0 && p[1]<count)return static_row(amx,p,r->mode);
        return -1;
    }
    if(r->mode==SAVES){
        nxv_info info;int *value;
        if(route.load_error)return -1;
        if(!bind_save(r))return op==NXVA_SYNC?0:-1;
        if(op==NXVA_UPDATE || (op==NXVA_GET && !p[2])){
            if(nxvc_card(engine.client,engine.session,&info)!=NXV_OK || p[1]<0 || (unsigned int)p[1]>=info.save_count)return -1;
            if(op==NXVA_UPDATE){
                /* Stock thumbnail writes display names and a 0/1/2 rendering flag.
                 * Keep the flag local. The provider still owns the save name. */
                if(p[2]==1)return 0;
                if(p[2] || !vm_span(amx,p[3],1,&value) || *value<0 || *value>2)return -1;
                r->row_status[p[1]]=(unsigned char)*value;return 0;
            }
            if(p[4]<=0 || !vm_span(amx,p[3],(unsigned int)p[4],&value))return -1;
            *value=r->row_status[p[1]];return 0;
        }
        return nxve_data_entry(op,amx,p);
    }
    return -1;
}
#define CALL(name,op) int name(void *amx,int *p){return data_call(op,amx,p);}
CALL(nxvr_dat_sync,NXVA_SYNC) CALL(nxvr_dat_num,NXVA_NUM) CALL(nxvr_dat_fields,NXVA_FIELDS) CALL(nxvr_dat_get,NXVA_GET) CALL(nxvr_dat_update,NXVA_UPDATE) CALL(nxvr_dat_close,NXVA_CLOSE)
static int xml_call(void *amx,int *p,const char *url,const char *arg){int at,*buffer,r;unsigned int a=((unsigned int)strlen(url)+4)/4,b=((unsigned int)strlen(arg)+4)/4;if(nxve_amx_allot(amx,(int)(a+b),&at,&buffer))return -1;literal(buffer,url);literal(buffer+a,arg);{int args[5]={16,at,p[2],at+(int)a*4,p[4]};r=nxvr_prior_xml(amx,args);}nxve_amx_release(amx,at);return r;}
/* The signed radio owns cursor movement. Route the new choice through the
 * browser's existing page-exit animation and XML load/poll sequence. */
static int message_id(const char *s){return s[0]+s[1]*256+s[2]*65536+s[3]*16777216;}

static void status_option(void *amx,int label,const char *option,int value)
{
    int args[4]={12,label,message_id(option),value};
    nxvr_status_native(STATUS_OPTION,amx,args);
}

static int status_object(unsigned int native,void *amx,int object)
{
    int args[2]={4,object};
    return nxvr_status_native(native,amx,args);
}

static int creation_status_text(route_page *r,const char *text)
{
    int at,*buffer,label=r->status_label;
    int args[4];
    void *amx=r->amx;
    if(!label || !status_object(STATUS_VALID,amx,label)){
        int parent=status_object(STATUS_DISP_2D,amx,0);
        int position[6]={20,0,0x42800000,0x43b80000,0,0}; /* 64, 368 */
        int color[6]={20,0,0x3f800000,0x3f800000,0x3f800000,0x3f800000};
        if(parent<=0)return 0;
        label=status_object(STATUS_LABEL,amx,parent);
        if(label<=0)return 0;
        r->status_label=label;
        status_option(amx,label,"FONT",status_object(STATUS_FONT,amx,0));
        status_option(amx,label,"HALN",0);
        status_option(amx,label,"VALN",1);
        status_option(amx,label,"FSIZ",16);
        status_option(amx,label,"ZSRT",3);
        position[1]=color[1]=label;
        nxvr_status_native(STATUS_POSITION,amx,position);
        nxvr_status_native(STATUS_COLOR,amx,color);
    }
    if(nxve_amx_allot(amx,(int)((strlen(text)+4)/4),&at,&buffer))return 0;
    literal(buffer,text);
    args[0]=12;args[1]=label;args[2]=message_id("UTF8");args[3]=at;
    nxvr_status_native(STATUS_TEXT,amx,args);
    nxve_amx_release(amx,at);
    status_object(STATUS_SHOW,amx,label);
    return 1;
}

int nxvr_strcmp(void *amx,int *p)
{
    static const char *const commands[]={"ccopy","cmove","cdelete"};
    static const char *const verbs[]={"Copy save to ","Move save to ","Delete this save"};
    route_page *r=route_for(amx);
    unsigned int pc,operation;
    char selected[256],locator[256],prompt[96];
    unsigned char row[NXVW_SAVE_BYTES];
    nxvg_location where;

    if(!route.fixed_enabled || !r || r->mode!=SAVES || parameters(amx,p)<3 || p[0]!=8)
        return nxvr_status_native(0x518df0,amx,p);
    pc=word((char *)amx+16);
    /* Pinned browser_thumb option dispatch, after the chosen menu item. */
    if(pc==0x221a4)operation=NXV_SAVE_COPY;
    else if(pc==0x22590)operation=NXV_SAVE_MOVE;
    else if(pc==0x2297c)operation=NXV_SAVE_DELETE;
    else return nxvr_status_native(0x518df0,amx,p);
    if(!string(amx,p[2],selected,sizeof(selected)) || strcmp(selected,commands[operation]))
        return nxvr_status_native(0x518df0,amx,p);
    if(route.edit_phase!=EDIT_IDLE || variable(amx,"BRSRCURL",locator,0) ||
       nxvg_route(locator,0,&where)!=NXV_OK || where.kind!=NXVG_SAVE ||
       where.session!=engine.session || nxvc_save(engine.client,where.session,where.index,row)!=NXV_OK) return 1;
    if(operation!=NXV_SAVE_DELETE && (row[36]&8u)) {
        creation_status_text(r,"This save is copy protected.");
        return 1;
    }
    strcpy(prompt,verbs[operation]);
    if(operation!=NXV_SAVE_DELETE)strcpy(prompt+strlen(prompt),slot_labels[route.fixed_slot^1]);
    strcpy(prompt+strlen(prompt),"?  X Confirm   Circle Cancel");
    if(!creation_status_text(r,prompt))return 1;
    memcpy(route.edit_name,row,sizeof(route.edit_name));
    route.edit_page=r;
    route.edit_operation=(int)operation;
    route.edit_slot=route.fixed_slot;
    route.edit_phase=EDIT_CONFIRM;
    /* Follow the stock return-to-grid branch. The confirmed worker owns this action. */
    return 1;
}

static int creation_input(route_page *r,unsigned int frame)
{
    int *focus,*list,selected;
    int args[3]={8,0,5964};
    void *amx=r->amx;
    /* browser.bnx compares frm-1068 (focus) to frm-1060 (HDD list),
     * then reads that list's "select" at 5964 before dispatching the row. */
    if(!r->list || frame<1068 || frame>0x7fffffffu || !vm_span(amx,(int)frame-1068,1,&focus) ||
       !vm_span(amx,(int)frame-1060,1,&list) || *list<=0 || *focus!=*list)return 0;
    args[1]=*list;
    selected=nxvr_prior_get_pub(amx,args);
    if(selected!=1 && !(NEXUS_PS1_VMC_PREVIEW && selected==2))return 0;
    if(!creation_status_text(r,selected==2?"Creating shared PS1 cards...":"Creating 64 MiB card..."))return 1;
    route.create_page=r;
    route.create_ps1=selected==2;
    route.create_requested=1;
    return 1;
}

int nxvr_send(void *amx,int *p){
    route_page *r=route_for(amx);
    unsigned int pc;
    if(parameters(amx,p)<7 || p[0]!=24)return nxvr_prior_send(amx,p);
    pc=word((char *)amx+16);
    if(pc==0xec38 && p[2]==message_id("TEX")){
        char marker[256];
        int virtual_card=r?(r->mode==CARDS || r->mode==CREATE):
            identity(amx,0) && argument(amx,"nexus_vmc",marker) &&
            (!strcmp(marker,"cards") || !strcmp(marker,"create"));
        if(virtual_card){
            /* Use the same album-item decode message and asset as the stock
             * Virtual Memory Card branch, instead of the Folder texture. */
            int args[4]={12,p[1],message_id("DCDE"),7352};
            return nxvr_prior_send_str(amx,args);
        }
    }
    if(r && r->mode==ROOT && pc==0xe9b8 && p[1]==r->radio && p[2]==message_id("MASK") && p[3]==0){
        int args[7]={24,p[1],p[2],1,p[4],p[5],p[6]};
        int result=nxvr_prior_send(amx,p);
        nxvr_prior_send(amx,args);
        return result;
    }
    return nxvr_prior_send(amx,p);
}
int nxvr_recv(void *amx,int *p){
    route_page *r=route_for(amx);int *msg,*a,*b,*focus,result=nxvr_prior_recv(amx,p);
    unsigned int frame;
    if(result && r && r==route.edit_page && route.edit_phase!=EDIT_IDLE && word((char *)amx+16)==0xc954 &&
       parameters(amx,p)>=6 && p[0]==20 && vm_span(amx,p[1],1,&msg) && vm_span(amx,p[3],1,&b) &&
       *msg==message_id("PUSH")){
        if(route.edit_phase==EDIT_CONFIRM && *b==message_id("RRGT")){
            route.edit_phase=EDIT_IDLE;route.edit_page=0;
            creation_status_text(r,"");
        }else if(route.edit_phase==EDIT_CONFIRM && *b==message_id("RDWN")){
            route.edit_phase=EDIT_QUEUED;
            creation_status_text(r,"Saving changes...");
            route.pending=0;nxve_retire();
        }
        *msg=0;
        return result;
    }
    if(!result || !r || (r->mode!=ROOT && r->mode!=CARDS && r->mode!=CREATE) || word((char *)amx+16)!=0x9c54 ||
       parameters(amx,p)<6 || p[0]!=20 || !vm_span(amx,p[1],1,&msg) ||
       !vm_span(amx,p[2],1,&a) || !vm_span(amx,p[3],1,&b))return result;
    if(r->mode==CARDS || r->mode==CREATE){
        if(r->mode==CARDS && *msg==message_id("PUSH") && !route.fixed_enabled){
            if(route.create_requested || route.create_pid ||
               (*b==message_id("RRGT") && creation_input(r,nxvr_amx_frame(amx)))){
                *msg=0;
                return result;
            }
        }
        if(*msg==message_id("PUSH") && (*b==message_id("RUP") ||
           (r->mode==CREATE && *b==message_id("RRGT"))))*msg=0;
        return result;
    }
    frame=nxvr_amx_frame(amx);
    /* The native call saves frm at AMX + 20; the main script stores focus at frm - 1068. */
    if(!r->radio || frame<1068 || frame>0x7fffffffu || !vm_span(amx,(int)frame-1068,1,&focus) || *focus!=r->radio)return result;
    if(*msg==message_id("PUSH") && *b==message_id("RUP")){
        int args[3]={8,r->radio,5580};
        if(nxvr_prior_get_pub(amx,args)==1)*msg=0;
        return result;
    }
    if(*msg==message_id("FOCS") && *a==message_id("RIGT")){
        int args[3]={8,r->radio,5580}; /* Pinned browser 'cursor' literal. */
        if(nxvr_prior_get_pub(amx,args)!=1)return result;
    }else{
        if(*msg!=message_id("CHNG"))return result;
        if(*a==2){*a=1;return result;} /* Folder retains its stock mode. */
        if(*a!=1)return result;
    }
    save_state(amx,route.root);route.have_root=1;r->open_cards=1;
    *msg=message_id("PUSH");*b=message_id("RDWN");
    return result;
}
int nxvr_get_pub(void *amx,int *p)
{
    int value=nxvr_prior_get_pub(amx,p);
    const unsigned char *program;
    char key[32];

    /* Stock Top Menu media monitor, after GetPubVar at AMX PC 0x20b4.
     * Keep the real status available to the explicit Play Disc scene. */
    if(value<0x10 || value>0x14 || !amx || word((char *)amx+16)!=0x20bc ||
       parameters(amx,p)<3 || p[0]!=8 || p[2]!=0x334)return value;
    program=pointer(word(amx));
    if(word(program+12)==1132 && word(program+16)==10260 &&
       word(program+20)==11176 && word(program+24)==16296 &&
       word(program+28)==0xc4c && string(amx,p[2],key,sizeof(key)) &&
       !strcmp(key,"cdvd_media_status"))return 0;
    return value;
}
int nxvr_set_pub(void *amx,int *p){
    route_page *r=route_for(amx);
    unsigned int pc=word((char *)amx+16);
    if(r && (r->mode==CARDS || r->mode==CREATE) && pc==0xeb78 && parameters(amx,p)>=4 && p[0]==12 && p[2]==7304 && p[3]==12288){
        int args[4]={12,p[1],p[2],r->mode==CREATE?0:8192};
        return nxvr_prior_set_pub(amx,args);
    }
    if(r && r->radio && parameters(amx,p)>=4 && p[0]==12 && p[1]==r->radio &&
       ((pc==0x97bc && p[2]==5572) || (pc==0x97fc && p[2]==5580))){
        int value=r->mode==ROOT?(p[3]==1?2:p[3]):0;
        int args[4]={12,p[1],p[2],value};
        if(pc==0x97fc && r->restore_cursor){r->restore_cursor=0;args[3]=1;}
        return nxvr_prior_set_pub(amx,args);
    }
    return nxvr_prior_set_pub(amx,p);
}
int nxvr_xml_load(void *amx,int *p){route_page *r=route_for(amx);char url[256],post[8],selection[256],args[256];unsigned int pc;
    if(!r)return nxvr_prior_xml(amx,p);
    if(parameters(amx,p)<5 || p[0]!=16)return -1;
    pc=word((char *)amx+16);
    if(p[4] || (pc!=0xb4a4 && pc!=0xfc20 && pc!=0xc8dc))return nxvr_prior_xml(amx,p);
    if(!string(amx,p[1],url,sizeof(url)) || !string(amx,p[2],post,sizeof(post)) || !string(amx,p[3],args,sizeof(args)))return -1;
    if(post[0])return nxvr_prior_xml(amx,p);
    if(pc==0xc8dc && r->mode==ROOT && r->open_cards &&
       (!strcmp(url,"../top.xml") || !strcmp(url,"file:/opt0/bn/script/top.xml"))){
        r->open_cards=0;memset(route.cards,0,sizeof(route.cards));
        strcpy(route.cards[0],"0");strcpy(route.cards[1],"0");strcpy(route.cards[2],"player");
        restore_state(amx,route.cards);
        return xml_call(amx,p,"file:/opt0/bn/script/utility/nexus-vmc-cards.xml","mode=ThumbReturn;nexus_vmc=cards;");
    }
    if(pc==0xb4a4 && r->mode==CARDS && (!strcmp(url,"browser_thumb.xml") || !strcmp(url,"file:/opt0/bn/script/utility/browser_thumb.xml")) && !strcmp(args,"device = HDD;")){
        if(variable(amx,"BrowserHDDURL",selection,0))return -1;
        if(route.fixed_enabled){
            int slot=fixed_slot(selection);
            if(slot<0)return -1;
            route.fixed_slot=slot;
            save_state(amx,route.cards);route.have_cards=1;route.pending=1;route.load_error=0;
            return xml_call(amx,p,"file:/opt0/bn/script/utility/nexus-vmc-fixed-grid.xml","device=HDD;nexus_vmc=grid;");
        }
        if(!strcmp(selection,"nexus-vmc:create") ||
           (NEXUS_PS1_VMC_PREVIEW && !strcmp(selection,"nexus-vmc:create-ps1"))){
            int previous=route.create_ps1,result;
            if(route.create_requested || route.create_pid)return -1;
            route.create_ps1=!strcmp(selection,"nexus-vmc:create-ps1");
            save_state(amx,route.cards);route.have_cards=1;
            strcpy(selection,"0");variable(amx,"BrowserAlbumNo",selection,1);
            result=xml_call(amx,p,"file:/opt0/bn/script/utility/nexus-vmc-cards.xml","mode=ThumbReturn;nexus_vmc=create;");
            if(result<0)route.create_ps1=previous;
            else route.create_requested=1;
            return result;
        }
        if(!strcmp(selection,"nexus-vmc:card/00000000")){
            save_state(amx,route.cards);route.have_cards=1;route.pending=1;route.load_error=0;
            return xml_call(amx,p,"file:/opt0/bn/script/utility/nexus-vmc-grid.xml","device=HDD;nexus_vmc=grid;");
        }
        return -1;
    }
    if(pc==0xc8dc && r->mode==CREATE && (!strcmp(url,"browser.xml") || !strcmp(url,"file:/opt0/bn/script/utility/browser.xml"))){
        if(route.have_cards)restore_state(amx,route.cards);
        return xml_call(amx,p,"file:/opt0/bn/script/utility/nexus-vmc-cards.xml","mode=ThumbReturn;nexus_vmc=cards;");
    }
    if(pc==0xfc20 && r->mode==SAVES && !strcmp(url,"file:/opt0/bn/script/utility/nexus-vmc-cards.xml")){
        route.pending=0;nxve_retire();if(route.have_cards)restore_state(amx,route.cards);
        return xml_call(amx,p,url,"mode=ThumbReturn;nexus_vmc=cards;");
    }
    if(pc==0xc8dc && r->mode==CARDS && (!strcmp(url,"browser.xml") || !strcmp(url,"file:/opt0/bn/script/utility/browser.xml"))){
        if(route.have_root)restore_state(amx,route.root);
        return xml_call(amx,p,"file:/opt0/bn/script/utility/browser.xml","nexus_vmc=return;");
    }
    return nxvr_prior_xml(amx,p);
}
static int attach_radio(void *amx,int *p){
    const char *folder_arg=" ; btn1 = ",*interval_arg=" ; interval = ";
    const char *middle=" ; btn1 = Virtual MC ; btn2 = ";
    const char *title="btn0 = Virtual Memory Card";
    char marker[256],args[216],adjusted_args[256],*split;
    int at,*buffer,result,mode=ROOT,restore=0;
    route_page *r;
    if(argument(amx,"nexus_vmc",marker)){
        if(!strcmp(marker,"cards"))mode=CARDS;
        else if(!strcmp(marker,"create")){
            mode=CREATE;title=route.create_ps1?"btn0 = Create Shared PS1 Pair":"btn0 = Create New Virtual MC";
        }
        restore=!strcmp(marker,"return");
    }
    if(!string(amx,p[4],args,sizeof(args)))return nxvr_prior_attach(amx,p);
    if(mode!=ROOT){
        for(split=args;*split && strncmp(split,interval_arg,strlen(interval_arg));++split){}
        if(!*split)return nxvr_prior_attach(amx,p);
        strcpy(adjusted_args,title);strcpy(adjusted_args+strlen(title),split);
    }else{
        unsigned int prefix;
        for(split=args;*split && strncmp(split,folder_arg,strlen(folder_arg));++split){}
        if(!*split)return nxvr_prior_attach(amx,p);
        prefix=(unsigned int)(split-args);
        memcpy(adjusted_args,args,prefix);strcpy(adjusted_args+prefix,middle);
        strcpy(adjusted_args+prefix+strlen(middle),split+strlen(folder_arg));
    }
    r=route_bind(amx,mode,0);
    if(!r || nxve_amx_allot(amx,(int)(strlen(adjusted_args)/4+1),&at,&buffer))return nxvr_prior_attach(amx,p);
    literal(buffer,adjusted_args);
    {int adjusted[5]={16,p[1],p[2],p[3],at};result=nxvr_prior_attach(amx,adjusted);}
    nxve_amx_release(amx,at);
    r->radio=p[1];r->restore_cursor=restore;
    return result;
}
int nxvr_attach(void *amx,int *p){route_page *r=route_for(amx);void *object,*child_script,*child;char file[64];int result;
    if(word((char *)amx+16)==0xe858 && identity(amx,0) && parameters(amx,p)>=5 &&
       p[0]==16 && string(amx,p[3],file,sizeof(file)) && !strcmp(file,"radio_button_v"))return attach_radio(amx,p);
    if(!r || (r->mode!=SAVES && r->mode!=CHILD))return nxvr_prior_attach(amx,p);
    if(parameters(amx,p)<5 || p[0]!=16 || !string(amx,p[3],file,sizeof(file)))return -1;
    result=nxvr_prior_attach(amx,p);object=nxve_object(p[1]);if(!object)return result;
    child_script=nxvr_hook_get(object,0x534d414cu);if(!child_script)return result;child=(char *)child_script+8;
    if(identity(child,2) || identity(child,3)){
        route_page *owner=route_for(r->owner);int kind=identity(child,2)?NXVE_GRID:NXVE_INFO;
        if(!owner || !route_bind(child,CHILD,r->owner) || nxve_bind_page(child,kind,r->owner)<0)return -1;
    }return result;
}
static route_page *cache_page(route_page *r){return r?route_for(r->owner):0;}
int nxvr_icon_load(void *amx,int *p){route_page *r=cache_page(route_for(amx));char url[256];int *token,result;
    if(!r)return nxve_icon_load(amx,p);
    if(parameters(amx,p)<7 || p[0]!=24 || p[1]<0 || p[1]>=1024 || !string(amx,p[2],url,sizeof(url)))return -1;
    if(!strcmp(url,"/opt0/bn/data/icon/damaged")){
        /* This belongs to the signed thumbnail's damaged-icon branch. Use
         * the save's validated locator and let the normal job report fallback. */
        engine_page *owned=page_for(amx);
        int at,*scratch,read[5],load[7];
        if(!owned || !owned->ready || owned->kind!=NXVE_THUMB)return -1;
        if(nxve_amx_allot(amx,16,&at,&scratch))return -1;
        read[0]=16;read[1]=p[1];read[2]=2;read[3]=at;read[4]=16;
        result=nxva_dispatch(&owned->data,owned->scope.epoch,&ops.memory,NXVA_GET,amx,read,5);
        if(result==0){memcpy(load,p,sizeof(load));load[2]=at;result=nxvj_dispatch(engine.jobs,owned->scope,&ops,NXVJ_ICON_LOAD,load,7);}
        nxve_amx_release(amx,at);
    }else {
        result=nxve_icon_load(amx,p);
    }
    if(!result && vm_span(amx,p[3],1,&token)){
        r->icon_token=*token;r->icon_index=p[1];
        r->fallback[(unsigned int)p[1]/8]&=(unsigned char)~(1u<<((unsigned int)p[1]%8));
    }
    return result;
}
int nxvr_icon_sync(void *amx,int *p){
    route_page *r=cache_page(route_for(amx));int *damaged,*status,result=nxve_icon_sync(amx,p);
    if(result==1 && r && r->icon_token==p[1] && vm_span(amx,p[3],1,&damaged) && *damaged && vm_span(amx,p[2],1,&status)){
        unsigned int index=(unsigned int)r->icon_index;
        r->fallback[index/8]|=(unsigned char)(1u<<(index%8));
        *status=0;
    }
    if(r && result!=0)r->icon_token=0;
    return result;
}
int nxvr_icon_cancel(void *amx,int *p){return nxve_icon_cancel(amx,p);}
int nxvr_set_option(void *amx,int *p){route_page *r=cache_page(route_for(amx));char path[64];unsigned int n=0,i;
    if(r && parameters(amx,p)>=4 && p[0]==12 && p[2]==FILE_OPTION && string(amx,p[3],path,sizeof(path)) && !strncmp(path,"/opt0/cache/ictmp",17) && strlen(path)==21){
        for(i=17;i<21;++i){if(path[i]<'0' || path[i]>'9')return -1;n=n*10+(unsigned int)(path[i]-'0');}
        if(n<1024 && (r->fallback[n/8]&(1u<<(n%8)))){
            void *obj=nxve_object(p[1]);
            for(i=0;i<32;++i)if(engine.renders[i].live && engine.renders[i].object==obj && !clear_render(amx,p[1],&engine.renders[i]))return -1;
            return option_text(amx,p[1],NXVR_DAMAGED);
        }
    }return nxve_set_option(amx,p);
}
int nxvr_free(void *amx,int *p){route_page *r=route_for(amx);nxv_info info;int *out;if(!r || (r->mode!=SAVES && r->mode!=CHILD))return nxvr_prior_free(amx,p);if(parameters(amx,p)<6 || p[0]!=20 || !vm_span(amx,p[5],1,&out))return -1;if(nxvc_card(engine.client,engine.session,&info)!=NXV_OK)return -1;*out=(int)info.sdk_model_free_clusters;return 0;}
static void read_create_steps(void){
    unsigned char steps[32];
    int i,n=(int)recv(route.create_fd,steps,sizeof(steps),0);
    for(i=0;i<n;++i)if(steps[i]>0 && steps[i]<NXVC_STEP_COUNT)route.create_step=steps[i];
}
static void create_tick(void){
    int status=0,pid;
    if(!route.fixed_checked){
        int (*path_access)(const char *,int)=nxve_dlsym(0,"access");
        route.fixed_checked=1;
        if(path_access && !path_access(NXVC_FIXED_ENABLED,R_OK)){
            route.fixed_enabled=1;
            route.fixed_provision=1;
            route.create_requested=1;
        }
    }
    if(route.create_requested){
        struct rlimit limit;struct sigaction disposition;int telemetry[2],flags,fixed=route.fixed_provision;
        int (*path_access)(const char *,int)=nxve_dlsym(0,"access");
        route.create_requested=route.fixed_provision=0;route.create_status=CREATE_START_FAILED;route.create_step=0;
        if(!path_access)return;
        if(path_access(NXVC_CREATE_ENABLED,R_OK) && path_access(NXVP_CREATE_CAP,R_OK)){
            route.create_status=CREATE_UNAVAILABLE;
            return;
        }
        /* Creation can be the first VMC action in a fresh dashboard. */
        if(!resolve_runtime() || getrlimit(RLIMIT_NOFILE,&limit) || limit.rlim_cur>65536 ||
           sigaction(SIGCHLD,0,&disposition) || disposition.sa_handler!=SIG_DFL ||
           (disposition.sa_flags&SA_NOCLDWAIT))return;
        if(socketpair(AF_UNIX,SOCK_STREAM,0,telemetry))return;
        flags=fcntl(telemetry[0],F_GETFL);
        if(telemetry[0]<3 || telemetry[1]<3 || flags<0 || fcntl(telemetry[0],F_SETFL,flags|O_NONBLOCK)<0){
            close(telemetry[0]);close(telemetry[1]);return;
        }
        pid=(int)fork();
        if(!pid){
            int fd;
            char *argv[]={(char *)NXVP_CREATE_HELPER,fixed?(char *)NXVC_PROVISION_FIXED_ARG:
                         route.create_ps1?(char *)NXVP_CREATE_PS1_ARG:0,0};
            static const char *const edits[]={"copy","move","delete"};
            char slot[]={(char)('0'+route.edit_slot),0};
            char *save_argv[]={(char *)NXVP_CREATE_HELPER,(char *)NXVC_EDIT_SAVE_ARG,
                               (char *)edits[route.edit_operation],slot,route.edit_name,0};
            char *env[]={0};
            if(dup2(telemetry[1],STDOUT_FILENO)<0)_exit(CREATE_START_FAILED);
            for(fd=3;fd<(int)limit.rlim_cur;++fd)close(fd);
            execve(argv[0],route.edit_phase==EDIT_RUNNING?save_argv:argv,env);_exit(CREATE_START_FAILED);
        }
        close(telemetry[1]);
        if(pid<0){close(telemetry[0]);return;}
        route.create_fd=telemetry[0];route.create_pid=pid;
    }
    if(!route.create_pid)return;
    read_create_steps();
    pid=(int)waitpid(route.create_pid,&status,WNOHANG);
    if(!pid || (pid<0 && errno==EINTR))return;
    read_create_steps();close(route.create_fd);
    route.create_status=pid==route.create_pid && WIFEXITED(status)?WEXITSTATUS(status):CREATE_FAILED;
    route.create_pid=0;
}
static void edit_finished(void)
{
    route_page *r=route.edit_page;
    static const char *const completed[]={"Save copied.","Save moved.","Save deleted."};
    int at,*cell,args[5];
    route.edit_phase=EDIT_IDLE;
    route.edit_page=0;
    if(!r || !r->live)return;
    if(!route.create_status)route.edit_result=completed[route.edit_operation];
    else if(route.create_status==1)route.edit_result="That save already exists on the other card.";
    else if(route.create_status==5)route.edit_result="The other card is full.";
    else if(route.create_status==2)route.edit_result="Save update needs recovery. Reopen Browse after restarting Nexus.";
    else route.edit_result="Could not update the save.";
    route.load_error=0;
    if(nxve_amx_allot(r->amx,1,&at,&cell))return;
    *cell=0;args[0]=16;args[1]=at;args[2]=at;args[3]=at;args[4]=0;
    if(xml_call(r->amx,args,"file:/opt0/bn/script/utility/nexus-vmc-fixed-grid.xml","device=HDD;nexus_vmc=grid;")<0){
        creation_status_text(r,route.edit_result);route.edit_result=0;route.pending=1;
    }
    nxve_amx_release(r->amx,at);
}
void nxvr_run_all(void){unsigned int i;int before,busy=route.create_requested || route.create_pid;
    int step=route.create_requested?0:route.create_step;
    if(route.edit_phase==EDIT_QUEUED && !nxve_phase() && !busy){
        route.create_requested=1;
        route.edit_phase=EDIT_RUNNING;
    }
    create_tick();
    if(route.edit_phase==EDIT_RUNNING && !route.create_requested && !route.create_pid)edit_finished();
    if(busy && !route.create_requested && !route.create_pid && route.create_page){
        const char *result=creation_result();
        char detail[96];
        if(route.create_step && (route.create_status==CREATE_RECOVERY_REQUIRED || route.create_status==CREATE_FAILED)){
            strcpy(detail,result);
            strcpy(detail+strlen(detail)," / ");
            strcpy(detail+strlen(detail),creation_steps[route.create_step]);
            result=detail;
        }
        creation_status_text(route.create_page,result);route.create_page=0;
    }else if(route.create_page && route.create_pid && route.create_step && step!=route.create_step){
        creation_status_text(route.create_page,creation_steps[route.create_step]);
    }
    if(route.pending && !nxve_phase() && (!route.fixed_enabled || (!route.create_requested && !route.create_pid))){
        int status;
        route.pending=0;
        if(route.fixed_enabled){
            char slot[2]={(char)('0'+route.fixed_slot),0};
            status=activate(NXVR_SOURCE_HELPER,NXV_FIXED_DEVICE,NXVR_CACHE_HELPER,NXVR_CACHE_BASE,0,512,slot);
        }else status=nxve_activate(NXVR_SOURCE_HELPER,NXVR_BACKING,NXVR_CACHE_HELPER,NXVR_CACHE_BASE);
        if(status!=NXV_MORE)route.load_error=1;
    }
    if(nxve_phase()==1 || nxve_phase()==2)for(i=0;i<12;++i)if(route.pages[i].live && route.pages[i].mode==SAVES)bind_save(&route.pages[i]);
    before=nxve_phase();nxve_run_all();if(before>0 && before<3 && nxve_phase()==3)for(i=0;i<12;++i)if(route.pages[i].live && route.pages[i].mode==SAVES)route.load_error=1;
    if(route.fixed_enabled && (route.load_error || route.edit_result))for(i=0;i<12;++i){
        route_page *r=&route.pages[i];
        if(r->live && r->mode==SAVES && !r->status_label && (nxve_phase()==2 || route.load_error)){
            creation_status_text(r,route.load_error?"Memory card unavailable.":route.edit_result);
            route.edit_result=0;
        }
    }
}
static int mutation(int op,void *amx,int *p){route_page *r=route_for(amx);if(r && r->mode!=ROOT)return -9;return nxve_data_entry(op,amx,p);}
#define MUT(name,op) int name(void *amx,int *p){return mutation(op,amx,p);}
MUT(nxvr_copy,NXVA_COPY) MUT(nxvr_move,NXVA_MOVE) MUT(nxvr_copy_folder,NXVA_COPY_FOLDER) MUT(nxvr_delete,NXVA_DELETE) MUT(nxvr_mkdir,NXVA_MKDIR) MUT(nxvr_format,NXVA_FORMAT)
