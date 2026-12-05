/* SPDX-License-Identifier: MIT. Explicit PS1 refresh and selected-file launch.
 * Only explicit refresh may publish generated sets through the exFAT journal. */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "nexus_mmce_internal.h"
#include "nexus_ps1_library.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "nexus_ps1_runtime.h"
#include "nexus_vmc_create_preview.h"
#include "nexus_vmc_create_console.h"
#include "sqlite.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
static const char *state_root=NX_PS1_ROOT,*disk_path=NX_MMCE_INTERNAL_PATH,*database="/opt1/database/sqlite/game.db";
static const char *stage="arguments";
static int volume_transaction(int (*publish)(struct nx_exfat *,void *),void *catalog)
{
#ifdef NX_PS1_HOST_TEST
    return nx_ps1_volume_transaction(disk_path,state_root,"",publish,catalog);
#else
    return nx_ps1_volume_transaction(disk_path,"/opt0/bn/nexus/vmc",NXVP_CREATE_CARD,publish,catalog);
#endif
}
#include "store.inc"
#include "artwork.inc"
struct disk { int fd;uint64_t size; };
static int disk_read(void *context,uint64_t at,void *data,size_t bytes)
{
    struct disk *d=context;size_t used=0;
    if(at>d->size||bytes>d->size-at)return -1;
    while(used<bytes) {
        ssize_t n=pread64(d->fd,(char *)data+used,bytes-used,(off64_t)(at+used));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return -1;
        used+=(size_t)n;
    }
    return 0;
}
struct probe { struct nx_exfat *volume;const struct nx_exfat_file *file; };
static int probe_read(void *context,uint64_t at,void *data,size_t bytes)
{ struct probe *p=context;return nx_exfat_read(p->volume,p->file,at,data,bytes)!=NX_EX_OK; }
struct scan {
    struct nx_ps1_catalog *catalog;
    const struct nx_ps1_catalog *saved;
    struct nx_exfat *volume;
    unsigned char seen[NX_PS1_RECORDS];
};
static unsigned path_index(const struct nx_ps1_catalog *c,const char *path)
{
    unsigned i;
    for(i=0;i<c->count;i++)if(!strcasecmp(c->records[i].path,path))break;
    return i;
}
static int discovered(void *context,const char *path,const struct nx_exfat_file *file)
{
    struct scan *s=context;struct nx_ps1_record *r=NULL;struct nx_ps1_info info;
    struct probe owner;struct nx_reader input;const char *name;size_t length;unsigned i;int valid,unchanged;
    if(file->directory||strncasecmp(path,"POPS/",5))return NX_EX_OK;
    name=strrchr(path,'/');name=name?name+1:path;length=strlen(name);
    if(length<5||strcasecmp(name+length-4,".VCD"))return NX_EX_OK;
    i=path_index(s->catalog,path);
    if(i==s->catalog->count) {
        unsigned old;
        if(!s->saved)return NX_EX_BAD; /* A new path appeared on pass two. */
        if(i==NX_PS1_RECORDS)return NX_EX_LIMIT;
        r=s->catalog->records+i;
        old=path_index(s->saved,path);
        if(old<s->saved->count)*r=s->saved->records[old];
        else {
            if(s->catalog->next_id==UINT64_MAX)return NX_EX_LIMIT;
            r->id=s->catalog->next_id++;
        }
        s->catalog->count++;
    }
    r=s->catalog->records+i;
    if(s->seen[i]||length-4>=sizeof(r->title))return NX_EX_BAD;
    s->seen[i]=1;
    unchanged=r->size==file->length&&r->modified==file->modified_token&&r->state!=NX_MISSING;
    owner.volume=s->volume;owner.file=file;input.context=&owner;input.size=file->length;input.read_at=probe_read;
    valid=file->length==file->valid_length&&!nx_ps1_probe(&input,&info);
    if(valid&&memcmp(r->header,info.header,20))unchanged=0;
    strcpy(r->path,path);memcpy(r->path,"POPS/",5);memcpy(r->title,name,length-4);r->title[length-4]=0;
    r->size=file->length;r->modified=file->modified_token;
    memset(r->serial,0,sizeof(r->serial));memset(r->header,0,20);
    if(valid){strcpy(r->serial,info.serial);memcpy(r->header,info.header,20);}
    r->state=!valid?NX_UNRECOGNIZED:unchanged?NX_DISCOVERED:NX_PENDING;
    return NX_EX_OK;
}
static int query(void *context,const char *sql)
{
    char *error=NULL;int result=sqlite_exec(context,sql,NULL,NULL,&error);
    if(error){fprintf(stderr,"PS1 catalog: %s\n",error);sqlite_freemem(error);}return result;
}
#include "retired.inc"
#define NX_REFRESH_WORKER
#include "nexus_refresh.h"
#include "nexus_refresh_rows.h"
static int card_preference(struct nx_ps1_request *request)
{
    char name[48];unsigned char *data=NULL;size_t bytes=0;int status;
    snprintf(name,sizeof(name),"card-%016llx",(unsigned long long)request->id);
    status=read_state(name,&data,&bytes,6);
    if(!status) {
        if(bytes!=5||memcmp(data,"NXPV",4)||data[4]>NX_PS1_CARD_MODE_MAX)status=-1;
        else request->card_mode=data[4];
    }
    free(data);
    return status;
}

static void set_state_name(char name[32], uint64_t id)
{
    snprintf(name,32,"set-%016llx",(unsigned long long)id);
}

static int read_card_choice(const char *name)
{
    unsigned char *data=NULL;size_t bytes=0;int status=read_state(name,&data,&bytes,6);
    int choice=NX_PS1_CHOICE_MISSING;
    if(status<0)choice=-1;
    if(!status)choice=bytes==5&&!memcmp(data,NX_PS1_CARD_CHOICE_MAGIC,4)&&data[4]<=NX_PS1_USE_PHYSICAL?data[4]:-1;
    free(data);return choice;
}

static int apply_card_choice(struct nx_ps1_request *request, int default_choice)
{
    unsigned saved=request->card_mode;
    request->card_mode &= NX_PS1_CARD_SHARED;
#if defined(NX_PS1_PHYSICAL_CARD_RUNTIME) && NX_PS1_PHYSICAL_CARD_RUNTIME == 3
    {
        char name[48];int choice;
        snprintf(name,sizeof(name),NX_PS1_CARD_CHOICE_PREFIX "%016llx",(unsigned long long)request->id);
        choice=read_card_choice(name);
        if(choice<0)return -1;
        if(choice==NX_PS1_CHOICE_MISSING) {
            if(saved & NX_PS1_CARD_PHYSICAL_WRITE)choice=NX_PS1_USE_PHYSICAL;
            else if(saved & NX_PS1_CARD_PHYSICAL_READ)choice=NX_PS1_USE_VIRTUAL;
            else choice=NX_PS1_USE_DEFAULT;
        }
        if(choice==NX_PS1_USE_DEFAULT)choice=default_choice;
        if(choice==NX_PS1_USE_PHYSICAL)request->card_mode |= NX_PS1_CARD_PHYSICAL_WRITE;
    }
#else
    (void)saved;
    (void)default_choice;
#endif
    return 0;
}
static int per_game_card_found(void *context,const char *path,const struct nx_exfat_file *file)
{
    (void)context;(void)path;(void)file;
    return NX_EX_END;
}
/* Initialize the shared default when neither a user choice nor an existing
 * per-game save or disc assignment binds this title to another card mode. */
static int shared_card_default(struct nx_exfat *v,struct nx_ps1_request *r)
{
    char name[48],path[1024];int status;
    struct stat st;
    snprintf(name,sizeof(name),"set-%016llx",(unsigned long long)r->id);
    if(!state_path(path,name)||!lstat(path,&st)||errno!=ENOENT)return 0;
    snprintf(name,sizeof(name),"POPS/CARDS/NX_%016llx",(unsigned long long)r->id);
    if(nx_exfat_walk_under(v,name,per_game_card_found,NULL)!=NX_EX_OK)return 0;
    snprintf(name,sizeof(name),"card-%016llx",(unsigned long long)r->id);
    status=store_state(name,"NXPV\1",5,0);
    if(status==1)return card_preference(r)<0?-1:0;
    if(status)return -1;
    r->card_mode=NX_PS1_CARD_SHARED;
    return 0;
}
static int refresh(struct nx_exfat *volume)
{
    struct nx_refresh_rows rows={0};
    struct nx_ps1_catalog c={0},saved={0};struct scan scan;unsigned char marker[16]={0},available[NX_PS1_RECORDS]={0};
    unsigned char *previous=NULL,*encoded=NULL;size_t previous_bytes=0,bytes=0;
    unsigned pass,i,published,art_count;int initial,status,result=-1,enabled,firmware,shared_cards,default_choice;char *error=NULL;sqlite *db=NULL;struct stat st;
    nx_ps1_marker(volume,marker);stage="saved PS1 catalog";
    status=catalog_load(&saved);initial=status==1;
    c=saved;c.records=NULL;c.count=0;
    if(initial){c.next_id=1;c.offset=volume->offset;c.volume_bytes=volume->length;c.serial=volume->serial;}
    else if(status||c.offset!=volume->offset||c.volume_bytes!=volume->length||c.serial!=volume->serial)goto end;
    if(!initial) {
        unsigned char zero[16]={0};
        if(memcmp(c.marker,zero,16)&&memcmp(c.marker,marker,16))goto end;
        if(nx_ps1_catalog_encode(&saved,&previous,&previous_bytes))goto end;
    }
    memcpy(c.marker,marker,16);
    c.records=calloc(NX_PS1_RECORDS,sizeof(*c.records));if(!c.records)goto end;
    if(c.generation==UINT64_MAX)goto end;
    for(pass=0;pass<2;pass++) {
        stage="explicit POPS enumeration";memset(&scan,0,sizeof(scan));scan.catalog=&c;scan.volume=volume;
        scan.saved=pass?NULL:&saved;
        if(nx_exfat_walk_under(volume,"POPS",discovered,&scan))goto end;
        if(pass)for(i=0;i<c.count;i++)if(!scan.seen[i])goto end;
        refresh_event(NX_REFRESH_PROGRESS,60+10*pass,0,0);
        volume->cached_fat_sector=UINT32_MAX;
    }
    stage="retired PS1 game identities";
    if(reconcile_retired(&c,&saved))goto end;
    c.generation++;enabled=runtime_enabled();firmware=nx_ps1_firmware(volume)==0;
    shared_cards=enabled&&firmware&&!nx_ps1_shared_cards(volume);
    default_choice=read_card_choice(NX_PS1_CARD_DEFAULT_NAME);
    for(i=0;enabled&&i<c.count;++i) {
        struct nx_ps1_group group;
        if(nx_ps1_group_find(&c,i,&group)&&group.member[0]==i){
            stage="publishing PS1 swap files";
            if(volume_transaction(nx_ps1_publish_sets,&c))goto end;
            volume->cached_fat_sector=UINT32_MAX;
            break;
        }
    }
    for(i=0;i<c.count;i++) {
        struct nx_ps1_request request;
        if(enabled&&firmware&&nx_ps1_catalog_select(&c,c.records[i].id,c.generation,&request)){
            status=card_preference(&request);
            if(status<0)continue;
            if(status==1&&shared_cards&&shared_card_default(volume,&request))goto end;
            if(apply_card_choice(&request,default_choice))continue;
            available[i]=request.card_mode==NX_PS1_CARD_SHARED?shared_cards:!nx_ps1_cards(volume,&request);
        }
    }
    stage="PS1 publication";
    if(nx_ps1_catalog_encode(&c,&encoded,&bytes)||lstat(database,&st)||!S_ISREG(st.st_mode))goto end;
    db=sqlite_open(database,0666,&error);if(!db)goto end;
    sqlite_busy_timeout(db,1000);
    if(refresh_ui)refresh_before(&rows,db,"Nexus PS1 library v1",nx_ps1_uri_id);
    if(store("incomplete","NXP1\n",5))goto end;
    if(store("catalog.nxp",encoded,bytes)||nx_ps1_publish(&c,available,query,db,&published)) {
        if(previous)store("catalog.nxp",previous,previous_bytes);
        else {char file[1024];if(state_path(file,"catalog.nxp"))unlink(file);}
        /* Keep the marker on failure, even after snapshot restoration. */
        goto end;
    }
    for(i=0;i<c.count;++i){
        struct nx_ps1_group group;
        char name[32];
        unsigned char count=0,*saved=NULL;size_t size=0;int same;
        int grouped=nx_ps1_group_find(&c,i,&group);
        if(grouped&&i==group.member[0])count=group.count;
        if(rows.valid&&(!grouped||count))refresh_present(&rows,c.records[i].id);
        snprintf(name,sizeof(name),"group-%016llx",(unsigned long long)c.records[i].id);
        status=read_state(name,&saved,&size,1);
        same=status==1?!count:status==0&&size==1&&saved[0]==count;
        free(saved);
        if(status<0||(!same&&store(name,&count,1)))goto end;
    }
    if(clear_incomplete())goto end;
    art_count=artwork(volume,&c);
    if(refresh_ui) {
        if(rows.valid)refresh_event(NX_REFRESH_PS1,rows.added,rows.count-rows.kept,0);
    } else printf("{\"ps1_refreshed\":true,\"generation\":%llu,\"rows\":%u,\"artwork\":%u}\n",(unsigned long long)c.generation,published,art_count);
    result=0;
end:
    if(error)sqlite_freemem(error);
    if(db)sqlite_close(db);
    free(previous);free(encoded);nx_ps1_catalog_free(&saved);nx_ps1_catalog_free(&c);return result;
}
static int launch(struct nx_exfat *volume,const char *uri,unsigned disc,int prepare)
{
    struct nx_ps1_catalog c;struct nx_ps1_request request;uint64_t id;char token[NX_PS1_TOKEN_BYTES],path[1024];struct stat st;int result=-1;
    char assignment[48];unsigned char *digest=NULL;size_t bytes=0;int status;
    struct nx_ps1_group group;unsigned i;int grouped=0;
    memset(&c,0,sizeof(c));stage="selected PS1 validation";
    if(!state_path(path,"incomplete")||lstat(path,&st)==0||errno!=ENOENT||!runtime_enabled()||
       !nx_ps1_uri_id(uri,&id)||catalog_load(&c)||!nx_ps1_catalog_select(&c,id,c.generation,&request)||
       card_preference(&request)<0)goto end;
    for(i=0;i<c.count;++i)if(c.records[i].id==id)break;
    if(i==c.count)goto end;
    if(apply_card_choice(&request,read_card_choice(NX_PS1_CARD_DEFAULT_NAME)))goto end;
    if(i<c.count&&nx_ps1_group_find(&c,i,&group)&&i==group.member[0]){
        unsigned mode=request.card_mode;
        unsigned slot=disc?disc-1:0;
        if(slot>=group.count||!nx_ps1_catalog_select(&c,c.records[group.member[slot]].id,c.generation,&request))goto end;
        request.id=id;request.card_mode=mode;grouped=1;
    }else if(disc||prepare)goto end;
    if(nx_ps1_resolve(volume,&request)||nx_ps1_dependencies(volume,&request))goto end;
    set_state_name(assignment,id);
    status=read_state(assignment,&digest,&bytes,sizeof(request.set_sha256));
    if(status<0)goto end;
    if(grouped&&(status!=0||disc||prepare)){
        unsigned char raw[1408];
        struct nx_ps1_arguments args;
        stage="automatic PS1 disc set";
        if(nx_ps1_group_descriptor(volume,&request,&c,&group,disc?disc-1:0,raw)||
           !nx_ps1_arguments_build(&request,&args))goto end;
#ifdef NX_PS1_HOST_TEST
        if(prepare){result=store(strrchr(args.descriptor,'/')+1,raw,sizeof(raw));goto end;}
#endif
        if(nx_ps1_resolve_set(volume,&request))goto end;
    }else if(status==0) {
        stage="assigned PS1 disc set";
        if(bytes!=sizeof(request.set_sha256))goto end;
        memcpy(request.set_sha256,digest,bytes);
        if(nx_ps1_resolve_set(volume,&request))goto end;
    }
    if(!nx_ps1_token_encode(&request,token))goto end;
    if(!store("launch",token,strlen(token)+1))result=0;
end:free(digest);nx_ps1_catalog_free(&c);return result;
}
#include "assignment.inc"
int main(int argc,char **argv)
{
    struct disk disk;struct nx_reader input;struct nx_hybrid_layout layout;struct nx_exfat volume;
    char lock_path[1024],receipt[1024];int lock=-1,result=-1;disk.fd=-1;
#ifdef NX_PS1_HOST_TEST
    if(argc<5)return 2;
    disk_path=argv[1];state_root=argv[2];database=argv[3];argc-=3;argv+=3;
#endif
    refresh_ui=argc==2&&!strcmp(argv[1],"refresh-ui");
    if(refresh_ui)argv[1]="refresh";
    if(!((argc==2&&(!strcmp(argv[1],"refresh")||!strcmp(argv[1],"shared-card")||!strcmp(argv[1],"recover-volume")))||
         ((argc==3||argc==4)&&!strcmp(argv[1],"launch"))||(argc==4&&!strcmp(argv[1],"assign"))||
#ifdef NX_PS1_HOST_TEST
         (argc==4&&!strcmp(argv[1],"prepare-group"))||
#endif
         ((argc==3||argc==4)&&!strcmp(argv[1],"sets"))))return 2;
    if(!state_path(lock_path,"lock")||!state_path(receipt,"launch"))return 2;
    stage="opening PS1 worker lock";
    lock=open(lock_path,O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0600);
    if(lock<0)goto end;
    stage="locking PS1 state";
    if(flock(lock,LOCK_EX|LOCK_NB))goto end;
    if(!strcmp(argv[1],"recover-volume")){
        stage="recovering the games volume";
        result=volume_transaction(NULL,NULL);goto end;
    }
    if(!strcmp(argv[1],"refresh")){
        const char *pending=NXVC_CREATE_JOURNAL;struct stat st;
#ifdef NX_PS1_HOST_TEST
        char journal[1024];
        if(!state_path(journal,"card-create.txn"))goto end;
        pending=journal;
#endif
        stage="checking for interrupted volume writes";
        if(lstat(pending,&st)==0){if(volume_transaction(NULL,NULL))goto end;}
        else if(errno!=ENOENT)goto end;
    }
    if((!strcmp(argv[1],"launch")||!strcmp(argv[1],"refresh"))&&unlink(receipt)&&errno!=ENOENT)goto end;
    if(!strcmp(argv[1],"assign")&&!strcmp(argv[3],"single")){
        result=set_action(NULL,argv[1],argv[2],argv[3]);goto end;
    }
    stage="read-only HDD";disk.fd=open64(disk_path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);if(disk.fd<0)goto end;
#ifdef NX_PS1_HOST_TEST
    {struct stat st;if(fstat(disk.fd,&st)||!S_ISREG(st.st_mode)||st.st_size<0)goto end;disk.size=(uint64_t)st.st_size;}
#else
    {struct nx_linux_metadata m;if(nx_linux_fstat64_metadata(disk.fd,&m)||!S_ISBLK(m.mode)||m.rdevice!=NX_MMCE_INTERNAL_RDEV||nx_linux_block_capacity(disk.fd,&disk.size))goto end;}
#endif
    input.context=&disk;input.size=disk.size;input.read_at=disk_read;
    stage="hybrid layout";if(nx_hybrid_layout(&input,&layout)||nx_exfat_open(&volume,&input,layout.exfat_offset,layout.exfat_length))goto end;
    if(!strcmp(argv[1],"shared-card")) {
        stage="shared PS1 cards";
        result=nx_ps1_shared_cards(&volume);
    } else if(!strcmp(argv[1],"sets")||!strcmp(argv[1],"assign"))
        result=set_action(&volume,argv[1],argv[2],argc==4?argv[3]:NULL);
    else if(argc==2)result=refresh(&volume);
    else if(argc==3||(argv[3][0]>='1'&&argv[3][0]<='4'&&!argv[3][1]))
        result=launch(&volume,argv[2],argc==4?argv[3][0]-'0':0,!strcmp(argv[1],"prepare-group"));
end:
    if(result)fprintf(stderr,"PS1 action stopped at %s; no launch receipt.\n",stage);
    if(disk.fd>=0)close(disk.fd);
    if(lock>=0)close(lock);
    return result?1:0;
}
