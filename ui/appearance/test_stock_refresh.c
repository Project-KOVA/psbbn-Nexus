/* Shared stock refresh scene, with scripted worker and signed-dialog states. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "../../include/nexus_refresh.h"
#define NEXUS_MUSIC_REFRESH 1
#define NEXUS_LIBRARY_PREVIEW 1
#define NEXUS_PS1_PREVIEW 1
#define NX_JACKET_WORKER "/jackets"
#define JACKET_REFRESH_URI "file:/opt0/bn/script/game/nexus-refresh.xml"
enum {DOM_GET_DATA=1,XML_LOAD_START,DISP_2D,CREATE_NULL,SET_PUBVAR,ATTACH_SCRIPT,CONFIRM=8192};
static int mem[4000],pc,selected,running,state,percent,wait_status;
static const char *result_id;
static struct nx_refresh_event events[8];
static unsigned event_count,event_next;
static char page[128],arguments[128],script[40],message[200];
static int *address(void *a,int at){(void)a;return mem+at/4;}
static int *literal(int *p,const char *s){while(*s)*p++=*s++;*p=0;return p;}
static int entry_file(void *a,int at,const char *s)
{int *p=address(a,at);while(*s&&*p==*s){p++;s++;}return !*s&&!*p;}
static void read_text(char *out,size_t cap,int at)
{int *p=address(0,at);while(*p){assert(cap-->1);*out++=(char)*p++;}*out=0;}
static int next_instruction(void *a){(void)a;return pc;}
static int find_script(void *a,int c,int d){(void)a;return c==2644&&d==64976;}
static int begin_scratch(void *a,int n,int *at,int **p)
{assert(n<=192);*at=8192;*p=address(a,*at);return 1;}
static void end_scratch(void *a,int at){(void)a;(void)at;}
static int vmc_creation_pending(void){return 0;}
static int guest_call(int n,void *cmd,int a,int b,int c)
{(void)n;(void)cmd;(void)a;(void)b;(void)c;return 0;}
int collection_refresh_pipe(int ends[2]){ends[0]=6;ends[1]=7;return 0;}
static int collection_settings_syscall(int n,uintptr_t a,uintptr_t b,uintptr_t c)
{
    if(n==4002)return 17;
    if(n==4007){assert(a==17&&c==1);*(int *)b=wait_status;return running?0:17;}
    if(n==4003){assert(a==6&&c==sizeof(events[0]));if(event_next==event_count)return -11;
        *(struct nx_refresh_event *)b=events[event_next++];return (int)c;}
    return 0;
}
static int self(void *a){(void)a;return 1;}
static void position(void *a,int o,float x,float y){(void)a;assert(o==3&&x==320&&y==224);}
static void set_option(void *a,int o,const char *s,int v){(void)a;assert(o==3&&!strcmp(s,"ZSRT")&&v==3);}
static void destroy(void *a,int *o){(void)a;*o=0;}
static void options_zero_pad(void *a,const int *v){*address(a,v[1])=*address(a,v[2])=0;}
static int native(int call,void *a,const int *v)
{
    if(call==DOM_GET_DATA){literal(address(a,v[3]),selected?result_id:"Other");return 1;}
    if(call==XML_LOAD_START){read_text(page,sizeof(page),v[1]);read_text(arguments,sizeof(arguments),v[3]);}
    if(call==DISP_2D)return 2;
    if(call==CREATE_NULL){assert(v[1]==2);return 3;}
    if(call==ATTACH_SCRIPT){read_text(script,sizeof(script),v[3]);read_text(message,sizeof(message),v[4]);state=1;}
    if(call==SET_PUBVAR&&entry_file(a,v[2],"progress"))percent=v[3];
    if(call==0x51ada8)return state;
    return 0;
}
#include "stock_refresh.inc"

int main(void)
{
    int load[]={16,64,0,0,0},pad[]={20,4,8,12,16,0},result;
    for(int media=0;media<=2;media++) {
        int music=media==1,movies=media==2;
        result_id=movies?"NEXUS-MOVIES-RESULT":music?"NEXUS-MUSIC-RESULT":"NEXUS-LIBRARY-RESULT";
        literal(address(0,64),movies?REFRESH_SCRIPT "nexus-movie-refresh.xml":music?REFRESH_SCRIPT "nexus-music-refresh.xml":JACKET_REFRESH_URI);
        pc=0xe004;assert(stock_refresh_xml(0,load,&result));
        assert(strstr(page,"nexus-refresh-busy.xml")&&strstr(arguments,"menu_id="));
        mem[1844/4]=42;pc=0x7ef4;selected=0;running=1;
        stock_refresh_pad(0,pad);assert(!refresh_view.pid);
        selected=1;stock_refresh_pad(0,pad);assert(refresh_view.pid==17&&!strcmp(script,"progress_window"));
        events[0]=(struct nx_refresh_event){NX_REFRESH_PROGRESS,55,0,0};
        event_next=0;event_count=1;mem[1]=CONFIRM;
        stock_refresh_pad(0,pad);assert(!mem[1]&&percent==55);
        events[1]=(struct nx_refresh_event){NX_REFRESH_PS2,3,1,0};
        events[2]=(struct nx_refresh_event){NX_REFRESH_PS1,0,2,0};
        events[3]=(struct nx_refresh_event){NX_REFRESH_USB,2,0,0};
        events[4]=(struct nx_refresh_event){NX_REFRESH_MUSIC,2,1,3};
        events[5]=(struct nx_refresh_event){NX_REFRESH_MOVIES,2,0,3};
        event_count=6;running=0;stock_refresh_pad(0,pad);
        if(!media){assert(refresh_view.step==SCAN_PS1);stock_refresh_pad(0,pad);
            assert(refresh_view.step==SCAN_ARTWORK);stock_refresh_pad(0,pad);}
        assert(percent==100);
        stock_refresh_pad(0,pad);assert(!strcmp(script,"progress_window"));
        state=2;stock_refresh_pad(0,pad);assert(!strcmp(script,"confirm_d"));
        assert(!strcmp(message,movies?"msg=Movies: 2 added, 0 removed, 3 skipped":music?"msg=Music: 2 added, 1 removed, 3 skipped":
            "msg=HDD PS2: 3 added, 1 removed\nHDD PS1: 0 added, 2 removed\nUSB: 2 hidden, 0 restored"));
        state=2;stock_refresh_pad(0,pad);mem[2]=0x4000;stock_refresh_pad(0,pad);assert(!mem[2]);
        stock_refresh_pad(0,pad);assert(mem[1]==CONFIRM&&mem[2]==CONFIRM);
        pc=0xe004;literal(address(0,64),movies?REFRESH_SCRIPT "movie/movie.xml":music?REFRESH_SCRIPT "music/music.xml":REFRESH_SCRIPT "game/game.xml");
        assert(!stock_refresh_xml(0,load,&result)&&!refresh_view.page);
        mem[1]=mem[2]=0;
    }
    refresh_view.page=PAGE_LIBRARY;refresh_view.received=1u<<NX_REFRESH_PS2;refresh_view.outcome=1;
    refresh_message(mem);read_text(message,sizeof(message),0);
    assert(strstr(message,"3 added")&&strstr(message,"HDD PS1: result unavailable")&&strstr(message,"Refresh incomplete"));
    return 0;
}
