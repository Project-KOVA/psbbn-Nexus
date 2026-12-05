/* SPDX-License-Identifier: MIT. Shared Refresh Library / Refresh Music page. */
#if NEXUS_MUSIC_REFRESH
#include "../../include/nexus_refresh.h"
#include "../../src/media/music_map.h"

#define REFRESH_SCRIPT "file:/opt0/bn/script/"
enum { PAGE_LIBRARY=1, PAGE_MUSIC, PAGE_MOVIES, STOCK_SCRIPT_STATE=0x51ada8 };
enum { REFRESH_ENTER, REFRESH_RUNNING, REFRESH_FINISH_BAR, REFRESH_RESULT, REFRESH_OPEN };
enum refresh_step { RECOVER_VOLUME, SCAN_PS2, SCAN_PS1, SCAN_ARTWORK, SCAN_MUSIC, SCAN_MOVIES };
static struct {
    int page, phase, pid, pipe, object, outcome;
    enum refresh_step step;
    unsigned progress, shown, received;
    struct nx_refresh_event results[NX_REFRESH_MOVIES_UPDATED+1];
} refresh_view;
extern int collection_refresh_pipe(int descriptors[2]);

static int refresh_command(const char *cmd)
{
    return guest_call(0x911ba0,(void *)cmd,0,0,0);
}

static int start_refresh_job(enum refresh_step step)
{
    int ends[2],pid=-1;
    const char *file=step==SCAN_MOVIES?"/opt0/bn/nexus/movies/register":
                     step==SCAN_MUSIC?NXMP3_REFRESH_WORKER:step==SCAN_PS2?"/opt0/bn/nexus/library/worker":
                     step==SCAN_ARTWORK?NX_JACKET_WORKER:"/opt0/bn/nexus/library/ps1/worker";
    const char *argv[]={file,step==RECOVER_VOLUME?"recover-volume":step==SCAN_ARTWORK?0:"refresh-ui",0};
    const char *env[]={0};
    refresh_view.step=step;
    if(collection_refresh_pipe(ends)<0)return 0;
    /* F_SETFL, O_NONBLOCK on the pinned MIPS Linux ABI. */
    if(collection_settings_syscall(4055,ends[0],4,0x80)==0)
        pid=collection_settings_syscall(4002,0,0,0);
    if(pid==0) {
        collection_settings_syscall(4006,ends[0],0,0);
        int report=step!=RECOVER_VOLUME && step!=SCAN_ARTWORK;
        if(!report || collection_settings_syscall(4063,ends[1],1,0)==1) {
            if(ends[1]!=1)collection_settings_syscall(4006,ends[1],0,0);
            collection_settings_syscall(4011,(uintptr_t)file,(uintptr_t)argv,(uintptr_t)env);
        }
        collection_settings_syscall(4001,1,0,0);
        __builtin_trap();
    }
    collection_settings_syscall(4006,ends[1],0,0);
    if(pid<0){collection_settings_syscall(4006,ends[0],0,0);return 0;}
    refresh_view.pid=pid;
    refresh_view.pipe=ends[0];
    return 1;
}

static void read_refresh_events(void)
{
    struct nx_refresh_event e;
    int count;
    while((count=collection_settings_syscall(4003,refresh_view.pipe,(uintptr_t)&e,sizeof(e)))!=0) {
        if(count==-4)continue;
        if(count!=(int)sizeof(e))break;
        if(e.kind==NX_REFRESH_PROGRESS) {
            if(e.first>refresh_view.progress && e.first<100)refresh_view.progress=e.first;
        } else if(e.kind>=NX_REFRESH_PS2 && e.kind<=NX_REFRESH_MOVIES_UPDATED) {
            refresh_view.results[e.kind]=e;
            refresh_view.received|=1u<<e.kind;
        }
    }
}

static int poll_refresh_job(void)
{
    int status=0;
    int pid=collection_settings_syscall(4007,refresh_view.pid,(uintptr_t)&status,1);
    read_refresh_events();
    if(!pid||pid==-4)return 0;
    int failed=(pid!=refresh_view.pid||status!=0);
    refresh_view.outcome|=failed;
    collection_settings_syscall(4006,refresh_view.pipe,0,0);
    refresh_view.pid=0;
    switch(refresh_view.step) {
    case RECOVER_VOLUME:
        if(failed)refresh_view.received|=1u<<NX_REFRESH_BUSY;
        else if(start_refresh_job(SCAN_PS2))return 0;
        else refresh_view.outcome=1;
        break;
    case SCAN_PS2:
        refresh_view.progress=55;
        if(start_refresh_job(SCAN_PS1))return 0;
        refresh_view.outcome=1;
        break;
    case SCAN_PS1:
        refresh_view.progress=88;
        if(refresh_view.outcome)break;
        if(start_refresh_job(SCAN_ARTWORK))return 0;
        refresh_view.outcome=1;
        refresh_view.received|=1u<<NX_REFRESH_ART_FAILED;
        break;
    case SCAN_ARTWORK:
        if(failed)refresh_view.received|=1u<<NX_REFRESH_ART_FAILED;
        break;
    case SCAN_MOVIES: case SCAN_MUSIC: break;
    }
    return 1;
}

static int has_refresh_result(unsigned kind)
{ return (refresh_view.received&(1u<<kind))!=0; }

static int *refresh_number(int *p,unsigned n)
{
    if(n>=10)p=refresh_number(p,n/10);
    *p++='0'+n%10; *p=0;
    return p;
}

static int *refresh_counts(int *p,unsigned kind,const char *first,const char *second)
{
    const struct nx_refresh_event *e=&refresh_view.results[kind];
    if(!has_refresh_result(kind))return literal(p,"result unavailable");
    p=literal(refresh_number(p,e->first),first);
    return literal(refresh_number(p,e->second),second);
}

static void refresh_message(int *p)
{
    p=literal(p,"msg=");
    if(has_refresh_result(NX_REFRESH_BUSY)){literal(p,"Drive recovery pending. Retry refresh.");return;}
    if(refresh_view.page==PAGE_MOVIES) {
        const struct nx_refresh_event *e=&refresh_view.results[NX_REFRESH_MOVIES];
        unsigned updated=has_refresh_result(NX_REFRESH_MOVIES_UPDATED)?refresh_view.results[NX_REFRESH_MOVIES_UPDATED].first:0;
        if(refresh_view.outcome||!has_refresh_result(NX_REFRESH_MOVIES)){literal(p,"Movie refresh failed. Check the drive and retry.");return;}
        if(!e->first&&!e->second&&!e->third&&!updated){literal(p,"No changes.");return;}
        p=refresh_counts(literal(p,"Movies: "),NX_REFRESH_MOVIES," added, "," removed, ");
        p=literal(refresh_number(p,e->third)," skipped");
        if(updated)literal(refresh_number(literal(p,", "),updated)," updated");
    } else if(refresh_view.page==PAGE_MUSIC) {
        if(!has_refresh_result(NX_REFRESH_MUSIC)){literal(p,"Music refresh failed. Check the drive and retry.");return;}
        p=refresh_counts(literal(p,"Music: "),NX_REFRESH_MUSIC," added, "," removed, ");
        literal(refresh_number(p,refresh_view.results[NX_REFRESH_MUSIC].third)," skipped");
    } else {
        p=refresh_counts(literal(p,"HDD PS2: "),NX_REFRESH_PS2," added, "," removed");
        p=refresh_counts(literal(p,"\nHDD PS1: "),NX_REFRESH_PS1," added, "," removed");
        if(!has_refresh_result(NX_REFRESH_USB_DISABLED))
            p=refresh_counts(literal(p,"\nUSB: "),NX_REFRESH_USB," hidden, "," restored");
        if(has_refresh_result(NX_REFRESH_ART_FAILED))literal(p,"\nArtwork refresh failed.");
        else if(refresh_view.outcome)literal(p,"\nRefresh incomplete.");
    }
}

static void refresh_public(void *amx,int object,int offset,int *buf,const char *name,int value)
{
    literal(buf,name);
    native(SET_PUBVAR,amx,(int[]){12,object,offset,value});
}

/* Same placement and attachment convention as game/game_dialog. top_list
 * stores its signed focus controller at data offset 1820. */
static int refresh_dialog(void *amx,int offset,int *buf,int result)
{
    int parent=native(DISP_2D,amx,(int[]){4,0});
    int object=native(CREATE_NULL,amx,(int[]){4,parent});
    if(object<=0)return 0;
    position(amx,object,320,224);
    set_option(amx,object,"ZSRT",3);
    buf[0]=0;
    literal(buf+1,result?"confirm_d":"progress_window");
    if(result)refresh_message(buf+24);
    else literal(buf+24,refresh_view.page==PAGE_MOVIES?"msg=Refreshing Movies":
                        refresh_view.page==PAGE_MUSIC?"msg=Refreshing Music":"msg=Refreshing Library");
    native(ATTACH_SCRIPT,amx,(int[]){16,object,offset,offset+4,offset+96});
    refresh_public(amx,object,offset,buf,"manager",self(amx));
    int *focus=address(amx,1820);
    if(focus&&*focus>0)refresh_public(amx,object,offset,buf,"focus",*focus);
    return object;
}

static int stock_refresh_xml(void *amx,const int *args,int *result)
{
    if(args[0]!=16||args[4]||next_instruction(amx)!=0xe004||!find_script(amx,2644,64976))return 0;
    int open_music=entry_file(amx,args[1],REFRESH_SCRIPT "music/music.xml");
    if(refresh_view.phase==REFRESH_OPEN && (open_music||entry_file(amx,args[1],REFRESH_SCRIPT "game/game.xml")||
                                           entry_file(amx,args[1],REFRESH_SCRIPT "movie/movie.xml")))
        refresh_view.page=0;
    if(open_music) {
        if(!refresh_view.pid&&!vmc_creation_pending()&&
           collection_settings_syscall(4033,(uintptr_t)NXMP3_REFRESH_PENDING,0,0)==0)
            refresh_command(NXMP3_REFRESH_WORKER " recover");
        return 0;
    }
    int game=entry_file(amx,args[1],JACKET_REFRESH_URI);
    int music=entry_file(amx,args[1],REFRESH_SCRIPT "nexus-music-refresh.xml");
    int movies=entry_file(amx,args[1],REFRESH_SCRIPT "nexus-movie-refresh.xml");
    if(!game&&!music&&!movies)return 0;
    int offset,*buf;
    if(!begin_scratch(amx,128,&offset,&buf)){*result=0;return 1;}
    if(refresh_view.pid){end_scratch(amx,offset);*result=0;return 1;}
    refresh_view.page=movies?PAGE_MOVIES:game?PAGE_LIBRARY:PAGE_MUSIC;
    refresh_view.phase=REFRESH_ENTER; refresh_view.object=0;
    refresh_view.progress=refresh_view.shown=refresh_view.received=0;
    refresh_view.outcome=0;
    literal(buf,REFRESH_SCRIPT "nexus-refresh-busy.xml");
    literal(buf+64,movies?"menu_id=NEXUS-MOVIES-BUSY;channel_id=BNCH-MOVIE":
                   game?"menu_id=NEXUS-LIBRARY-BUSY;channel_id=BNCH-UTILITY":"menu_id=NEXUS-MUSIC-BUSY;channel_id=BNCH-MUSIC");
    /* xmlLoadStart(uri, post, args, window mode). */
    *result=native(XML_LOAD_START,amx,(int[]){16,offset,args[2],offset+256,args[4]});
    end_scratch(amx,offset);
    return 1;
}

static void stock_refresh_pad(void *amx,const int *args)
{
    if(!refresh_view.page||next_instruction(amx)!=0x7ef4||!find_script(amx,2644,64976))return;
    int offset,*buf,*item=address(amx,1844);
    if(!item||!*item||!begin_scratch(amx,192,&offset,&buf))return;
    literal(buf,"id");
    if(!native(DOM_GET_DATA,amx,(int[]){16,*item,offset,offset+16,32})||
       !entry_file(amx,offset+16,refresh_view.page==PAGE_MOVIES?"NEXUS-MOVIES-RESULT":
                                 refresh_view.page==PAGE_MUSIC?"NEXUS-MUSIC-RESULT":"NEXUS-LIBRARY-RESULT"))goto done;
    if(refresh_view.phase==REFRESH_OPEN) {
        int *held=address(amx,args[1]),*edge=address(amx,args[2]);
        if(held&&edge&&!*held&&!*edge){*held=*edge=CONFIRM;goto done;}
    }
    options_zero_pad(amx,args);
    switch(refresh_view.phase) {
    case REFRESH_ENTER:
        refresh_view.object=refresh_dialog(amx,offset,buf,0);
        int busy=vmc_creation_pending();
        if(busy&&refresh_view.page!=PAGE_LIBRARY) {
            refresh_view.received|=1u<<NX_REFRESH_BUSY;
            refresh_view.phase=REFRESH_FINISH_BAR;
        }
        else if(start_refresh_job(busy?RECOVER_VOLUME:refresh_view.page==PAGE_MOVIES?SCAN_MOVIES:
                                  refresh_view.page==PAGE_MUSIC?SCAN_MUSIC:SCAN_PS2))
            refresh_view.phase=REFRESH_RUNNING;
        else {refresh_view.outcome=1;refresh_view.phase=REFRESH_FINISH_BAR;}
        break;
    case REFRESH_RUNNING:
        if(poll_refresh_job()){refresh_view.progress=100;refresh_view.phase=REFRESH_FINISH_BAR;}
        if(refresh_view.object&&refresh_view.shown!=refresh_view.progress) {
            refresh_public(amx,refresh_view.object,offset,buf,"progress",refresh_view.progress);
            refresh_view.shown=refresh_view.progress;
        }
        break;
    case REFRESH_FINISH_BAR:
        if(refresh_view.object && refresh_view.shown==100 &&
           native(STOCK_SCRIPT_STATE,amx,(int[]){4,refresh_view.object})==1)break;
        destroy(amx,&refresh_view.object);
        refresh_view.object=refresh_dialog(amx,offset,buf,1);
        refresh_view.phase=REFRESH_RESULT;
        break;
    case REFRESH_RESULT:
        if(!refresh_view.object || native(STOCK_SCRIPT_STATE,amx,(int[]){4,refresh_view.object})!=1) {
            destroy(amx,&refresh_view.object);
            refresh_view.phase=REFRESH_OPEN;
        }
        break;
    }
done:
    end_scratch(amx,offset);
}
#endif
