/* Exercise the signed label menu's automatic Check Status action. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#define NEXUS_MUSIC_REFRESH 1
enum { DOM_GET_DATA = 1, XML_LOAD_START, CONFIRM = 8192 };
static int cells[1024], pc, wait_status, running, selected = 1;
static unsigned tick;
static char page[128];
static int *address(void *a, int n) { (void)a; return cells+n/4; }
static void literal(int *p, const char *s) { while (*s) *p++ = *s++; *p = 0; }
static int entry_file(void *a, int n, const char *s)
{
    int *p = address(a,n);
    while (*s && *p == *s) { ++p; ++s; }
    return !*s && !*p;
}
static int next_instruction(void *a) { (void)a; return pc; }
static int find_script(void *a,int code,int data) { (void)a; return code==2644 && data==64976; }
static unsigned collection_ticks(void) { return tick; }
static int begin_scratch(void *a,int n,int *offset,int **buf)
{ (void)n; *offset=2048; *buf=address(a,*offset); return 1; }
static void end_scratch(void *a,int n) { (void)a; (void)n; }
static int vmc_creation_pending(void) { return 0; }
static int guest_call(int n,const char *cmd,int b,int c,int d)
{ (void)n; (void)cmd; (void)b; (void)c; (void)d; return 0; }
static int collection_settings_syscall(int call,uintptr_t pid,uintptr_t status,uintptr_t flags)
{
    (void)flags;
    if (call==4002) return 17;
    if (call==4007 && !running) { *(int *)status=wait_status; return (int)pid; }
    return 0;
}
static int native(int call,void *a,const int *args)
{
    if (call==DOM_GET_DATA) {
        assert(args[1]==42 && entry_file(a,args[2],"id"));
        literal(address(a,args[3]),selected?"NEXUS-MUSIC-CHECK":"NEXUS-MUSIC-OPEN");
    } else {
        int *p=address(a,args[1]); unsigned i=0;
        while (*p) { assert(i+1<sizeof(page)); page[i++]=(char)*p++; }
        page[i]=0;
    }
    return 1;
}
#include "music_refresh.inc"

int main(void)
{
    int load[]={16,64,0,0,0}, pad[]={20,4,8,12,16,0}, result, outcome;
    cells[1844/4]=42;
    for (outcome=0; outcome<2; ++outcome) {
        running=1; pc=0xe004;
        literal(address(0,64),MUSIC_SCRIPT "nexus-music-refresh.xml");
        assert(music_refresh_xml(0,load,&result) && music_busy_page);
        pc=0x7ef4; tick+=12; music_complete_page(0,pad);
        assert(!cells[1] && !cells[2]);
        running=0; wait_status=outcome<<8; selected=0;
        tick+=12; music_complete_page(0,pad); assert(!cells[1]);
        selected=1; cells[2]=0x4000;
        tick+=12; music_complete_page(0,pad); assert(!cells[1] && cells[2]==0x4000);
        cells[2]=0; tick+=12; music_complete_page(0,pad);
        assert(cells[1]==CONFIRM && cells[2]==CONFIRM && !music_busy_page);
        cells[1]=cells[2]=0; tick+=12; music_complete_page(0,pad); assert(!cells[1]);
        pc=0xe004; literal(address(0,64),MUSIC_SCRIPT "nexus-music-check.xml");
        assert(music_refresh_xml(0,load,&result));
        assert(!strcmp(page,outcome? MUSIC_SCRIPT "nexus-music-error.xml": MUSIC_SCRIPT "nexus-music-status.xml"));
    }
    return 0;
}
