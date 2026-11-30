/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Nexus paired bitmap themes. Stock signed background owns motion and fades. */
#include <stdint.h>
#include "paired_addresses.h"
extern int wp_call(uint32_t,void *,uintptr_t,uintptr_t,uintptr_t);
extern int wp_syscall(unsigned,const void *,const void *,unsigned);
static unsigned selected; /* 0=unread, 1=original, 2=nebula, 3=eclipse */
volatile unsigned paired_wallpaper_debug[8];

static int equal(const char *a,const char *b,unsigned n) {
    for(unsigned i=0;i<n;i++) if(a[i]!=b[i]) return 0;
    return 1;
}
static unsigned length(const char *s,unsigned limit) {
    unsigned n=0; while(n<limit && s[n]) ++n; return n;
}
static unsigned read_preference(void) {
    if(selected) return selected;
    char data[64]; data[0]=0;
    int n=wp_syscall(4085,"/opt0/bn/nexus/appearance/state/wallpaper-layers",data,sizeof(data));
    selected=1;
    if(n==20 && equal(data,"../wallpapers/nebula",20)) selected=2;
    if(n==21 && equal(data,"../wallpapers/eclipse",21)) selected=3;
    return selected;
}

static int publish_link(const char *state, const char *pattern, const char *target) {
    char pending[80];
    unsigned count=0; do { pending[count]=pattern[count]; } while(pattern[count++]);
    unsigned pid=(unsigned)wp_syscall(4020,0,0,0);
    for(unsigned i=1;i<=8;i++) { pending[count-1-i]=(char)('A'+(pid&15)); pid>>=4; }
    wp_syscall(4010,pending,0,0);
    int result=wp_syscall(4083,target,pending,0);
    if(!result) {
        result=wp_syscall(4038,pending,state,0);
        if(result) wp_syscall(4010,pending,0,0);
    }
    return result;
}

/* Only these exact local page names may publish an appearance preference. */
void wallpaper_apply(const char *uri) {
    unsigned n=length(uri,128);
    if(n>=5 && equal(uri,"file:",5)) { uri+=5; n-=5; }
    static const char *const pages[]={
        "/opt0/bn/script/nexus-paired-original.xml",
        "/opt0/bn/script/nexus-paired-nebula.xml",
        "/opt0/bn/script/nexus-paired-eclipse.xml"};
    static const char *const links[]={"../wallpapers/original","../wallpapers/nebula","../wallpapers/eclipse"};
    unsigned choice=0;
    for(unsigned i=0;i<3;i++) if(n==length(pages[i],128) && equal(uri,pages[i],n)) choice=i+1;
    if(!choice || choice==read_preference()) return;
    int result=publish_link("/opt0/bn/nexus/appearance/state/wallpaper-layers",
                            "/opt0/bn/nexus/appearance/state/.paired-00000000",links[choice-1]);
    if(!result) {
        selected=choice;
        /* Original background lifecycle retires cached textures/scripts;
         * the ensuing original Top Menu page creates CommonBG afresh. */
        wp_call(PAIR_RETIRE_BG,(void *)(uintptr_t)500,0,0,0);
        ++paired_wallpaper_debug[1];
    }
    paired_wallpaper_debug[2]=(unsigned)result;
}

static unsigned word(const unsigned char *p) {
    return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;
}
int paired_create_cloud(void *amx,const int *args) {
    int handle=wp_call(PAIR_CREATE_CLOUD,amx,(uintptr_t)args,0,0);
    if(handle>0 && args[0]==4) {
        const unsigned char *b=(void *)(uintptr_t)word(amx);
        if(word(b+12)==1180 && word(b+16)==15988 && read_preference()>1) {
            /* Exact signed common/bg identity is independently hash-pinned by
             * the image builder. Its script never calls Show on this Cloud. */
            int hide[]={4,handle};
            wp_call(PAIR_HIDE,amx,(uintptr_t)hide,0,0);
            ++paired_wallpaper_debug[0];
        }
    }
    return handle;
}
