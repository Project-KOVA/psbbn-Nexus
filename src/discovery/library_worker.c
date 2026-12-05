/* SPDX-License-Identifier: MIT. Explicit refresh and selected-file validation.
 * Game sources are read-only. Catalog and launch receipts live on the system.
 */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "nexus_mmce_internal.h"
#include "nexus_game_bootstrap.h"
#include "nexus_library.h"
#include "nexus_library_policy.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "sqlite.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#define NX_REFRESH_WORKER
#include "nexus_refresh.h"
#include "nexus_refresh_rows.h"
#define NX_MMCE_FIRST_ID UINT64_C(0x4000000000000000)
int nx_mmce_walk(int fd,nx_exfat_visitor visitor,void *context);
int nx_mmce_pread(int fd,const char *path,uint64_t offset,void *data,size_t bytes);

#ifndef NX_LIBRARY_USB_PREVIEW
#define NX_LIBRARY_USB_PREVIEW 0
#endif

static const char *root=NX_LIBRARY_ROOT,*source_path=NX_MMCE_INTERNAL_PATH,*database="/opt1/database/sqlite/game.db";
static const char *stage="arguments";
static int path(char out[1024],const char *name);
static const char *catalog_name="games.nxc",*marker_name="incomplete";
static char blocked[8192];
static int runtime_policy(void)
{
    char file[1024];int fd;ssize_t n;size_t used=0;struct stat st;
    if(!path(file,"capabilities"))return -1;
    fd=open(file,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);if(fd<0)return -1;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<6||st.st_size>=(int)sizeof(blocked)){close(fd);return -1;}
    while(used<(size_t)st.st_size) {
        n=read(fd,blocked+used,(size_t)st.st_size-used);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){close(fd);return -1;}used+=(size_t)n;
    }
    if(close(fd)||!nx_library_policy_valid(blocked,used))return -1;
    blocked[used]=0;return 0;
}
struct disk { int fd; uint64_t size; };
static int read_at(void *context,uint64_t offset,void *data,size_t size)
{
    struct disk *disk=context;size_t used=0;
    if(offset>disk->size||size>disk->size-offset)return -1;
    while(used<size) {
        ssize_t n=pread64(disk->fd,(char *)data+used,size-used,(off64_t)(offset+used));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return -1;
        used+=(size_t)n;
    }
    return 0;
}
static int path(char out[1024],const char *name)
{ return snprintf(out,1024,"%s/%s",root,name)>0&&strlen(out)<1023; }
static int publish(const char *name,const void *data,size_t bytes)
{
    char target[1024],temp[1024];size_t done=0;int fd=-1,dir=-1,result=-1;
    if(!path(target,name)||snprintf(temp,sizeof(temp),"%s.tmp.XXXXXX",target)>=(int)sizeof(temp))return -1;
    dir=open(root,O_RDONLY|O_DIRECTORY);if(dir<0)return -1;
    fd=mkstemp(temp);if(fd<0)goto end;
    if(fchmod(fd,0644))goto end;
    while(done<bytes) {
        ssize_t n=write(fd,(const char *)data+done,bytes-done);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)goto end;
        done+=(size_t)n;
    }
    if(fsync(fd))goto end;
    if(close(fd)){fd=-1;goto end;}fd=-1;
    if(rename(temp,target)||fsync(dir))goto end;
    result=0;
end:
    if(fd>=0)close(fd);
    if(result)unlink(temp);
    close(dir);return result;
}
static int load(struct nx_catalog *catalog)
{
    char file[1024];int fd,result=-1;struct stat st;unsigned char *data;size_t done=0;
    if(!path(file,catalog_name))return -1;
    fd=open(file,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?1:-1;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<64||st.st_size>NX_MAX_CATALOG_BYTES){close(fd);return -1;}
    data=malloc((size_t)st.st_size);if(!data){close(fd);return -1;}
    while(done<(size_t)st.st_size) {
        ssize_t n=read(fd,data+done,(size_t)st.st_size-done);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)goto end;
        done+=(size_t)n;
    }
    result=nx_catalog_decode(data,done,catalog);
end:
    free(data);close(fd);return result;
}
static int clear_incomplete(void)
{
    char marker[1024];int dir,result;
    if(!path(marker,marker_name)||(unlink(marker)&&errno!=ENOENT))return -1;
    dir=open(root,O_RDONLY|O_DIRECTORY);if(dir<0)return -1;
    result=fsync(dir);close(dir);
    if(result)publish(marker_name,"NXL2\n",5);
    return result;
}
struct probe { struct nx_exfat *volume; const struct nx_exfat_file *file; int card_fd; const char *relative; };
static int iso_read(void *context,uint64_t offset,void *data,size_t size)
{
    struct probe *p=context;
    if(p->card_fd>=0)return nx_mmce_pread(p->card_fd,p->relative,offset,data,size);
    return nx_exfat_read(p->volume,p->file,offset,data,size)!=NX_EX_OK;
}
static int probe_iso(void *context,struct nx_iso_info *info,int *stable)
{
    struct probe *p=context;struct nx_reader reader;
    reader.context=p;reader.size=p->file->length;reader.read_at=iso_read;
    *stable=p->file->length==p->file->valid_length;
    {
        int result=nx_iso_probe(&reader,info);
        return p->card_fd>=0&&result==NX_ISO_IO?-1:result;
    }
}
static const struct nx_record *record_at(const struct nx_catalog *catalog,const char *relative)
{
    unsigned i;
    for(i=0;i<catalog->count;i++)if(!strcmp(catalog->records[i].path,relative))return catalog->records+i;
    return NULL;
}
static int has_id(const struct nx_catalog *catalog,uint64_t id)
{
    unsigned i;
    for(i=0;i<catalog->count;i++)if(catalog->records[i].id==id)return 1;
    return 0;
}
struct scan { struct nx_scan core; struct nx_exfat *volume; const struct nx_catalog *saved; int card_fd; };
static int found(void *context,const char *relative,const struct nx_exfat_file *file)
{
    struct scan *s=context;struct probe p;const char *name;char title[NX_TITLE_BYTES];size_t length;
    struct nx_catalog *working=s->core.catalog;const struct nx_record *old;
    if(file->directory||!nx_game_path_media(relative))return NX_EX_OK;
    name=strrchr(relative,'/');name=name?name+1:relative;length=strlen(name);
    if(length<5||strcasecmp(name+length-4,".iso"))return NX_EX_OK;
    if(length-4>=sizeof(title))return NX_EX_LIMIT;
    /* Only observed paths take slots. Reuse saved probe data on unchanged files. */
    if(s->saved&&(old=record_at(s->saved,relative))!=NULL) {
        if(working->count==NX_MAX_RECORDS)return NX_EX_LIMIT;
        working->records[working->count++]=*old;
    }
    memcpy(title,name,length-4);title[length-4]=0;p.volume=s->volume;p.file=file;
    p.card_fd=s->card_fd;p.relative=relative;
    return nx_scan_observe(&s->core,relative,title,file->length,file->modified_token,probe_iso,&p)?NX_EX_BAD:NX_EX_OK;
}
static int same_iso(const struct nx_record *a,const struct nx_record *b)
{
    return a->probe_result==NX_ISO_OK&&b->probe_result==NX_ISO_OK&&a->size==b->size&&
        a->mtime_ns==b->mtime_ns&&!strcmp(a->game_id,b->game_id)&&!strcmp(a->boot_path,b->boot_path);
}
static void reconcile_usb(struct nx_catalog *catalog,const struct nx_catalog *saved)
{
    unsigned i,j,output=0;
    for(i=0;i<catalog->count;i++) {
        struct nx_record *current=catalog->records+i;
        const struct nx_record *missing=NULL;
        unsigned matches=0;
        if(current->id<saved->next_id||current->state!=NX_DISCOVERED)continue;
        for(j=0;j<catalog->count;j++) {
            if(i!=j&&same_iso(current,catalog->records+j))matches++;
        }
        if(matches)continue;
        for(j=0;j<saved->count;j++) {
            const struct nx_record *old=saved->records+j;
            if(same_iso(current,old)&&!record_at(catalog,old->path)) {
                missing=old;
                matches++;
            }
        }
        if(matches==1)current->id=missing->id;
    }
    for(i=0;i<catalog->count;i++)
        if(catalog->records[i].id<saved->next_id||catalog->records[i].state==NX_DISCOVERED)
            catalog->records[output++]=catalog->records[i];
    catalog->count=output;
}
static int query(void *context,const char *sql)
{
    char *error=NULL;int result=sqlite_exec(context,sql,NULL,NULL,&error);
    if(error){fprintf(stderr,"Library database: %s\n",error);sqlite_freemem(error);}return result;
}
struct retired_match { uint64_t id; unsigned count; };
static int retired_id(void *context,int columns,char **values,char **names)
{
    struct retired_match *match=context;
    (void)names;
    if(columns!=1||!values[0]||!nx_library_id(values[0],&match->id))return 1;
    match->count++;
    return 0;
}
static int mark_archive_table(void *context,int columns,char **values,char **names)
{
    (void)columns;(void)values;(void)names;
    *(int *)context=1;
    return 0;
}
static int restore_ids(struct nx_catalog *catalog,const struct nx_catalog *saved,sqlite *archive)
{
    unsigned i;
    for(i=0;i<catalog->count;i++) {
        struct nx_record *r=catalog->records+i;
        struct retired_match match={0,0};
        char size[24],mtime[24];
        if(r->id<saved->next_id||r->stable!=2)continue;
        snprintf(size,sizeof(size),"%llu",(unsigned long long)r->size);
        snprintf(mtime,sizeof(mtime),"%llu",(unsigned long long)r->mtime_ns);
        if(sqlite_exec_printf(archive,
            "select uri from retired where source='%q' and path='%q' and bytes='%s' and game='%q' and boot='%q' "
            "and (game<>'' or modified='%s') limit 2",retired_id,&match,NULL,
            catalog->source,r->path,size,r->game_id,r->boot_path,mtime))return -1;
        if(match.count==1&&match.id<saved->next_id&&!has_id(saved,match.id)&&!has_id(catalog,match.id)&&
           ((match.id>=NX_LIBRARY_USB_ID)==(r->id>=NX_LIBRARY_USB_ID)))r->id=match.id;
    }
    return 0;
}
static int preserve_ids(struct nx_catalog *catalog,const struct nx_catalog *saved,unsigned usb)
{
    char file[1024];struct stat st;sqlite *archive;unsigned i;
    int existing_file=0,exists=0,result=-1,dir;
    if(!path(file,"retired.db"))return -1;
    if(lstat(file,&st)==0) {
        if(!S_ISREG(st.st_mode))return -1;
        existing_file=1;
    } else {
        if(errno!=ENOENT)return -1;
        if(usb)reconcile_usb(catalog,saved);
        /* Skip creating the archive until there is a confirmed removal. */
        for(i=0;i<saved->count;i++)if(!has_id(catalog,saved->records[i].id))break;
        if(i==saved->count)return 0;
    }
    archive=sqlite_open(file,0600,NULL);if(!archive)return -1;
    if(sqlite_exec(archive,"select name from sqlite_master where type='table' and name='retired'",
                   mark_archive_table,&exists,NULL)||query(archive,"begin transaction"))goto end;
    if(!exists&&query(archive,"create table retired(uri text,source text,path text,"
                              "bytes text,modified text,game text,boot text,primary key(source,uri));"
                              "create index retired_path on retired(source,path)"))goto rollback;
    /* Prefer an exact historical path to an inferred USB rename. */
    if(exists&&restore_ids(catalog,saved,archive))goto rollback;
    if(usb&&existing_file)reconcile_usb(catalog,saved);
    for(i=0;i<saved->count;i++) {
        const struct nx_record *r=saved->records+i;
        char uri[40],size[24],mtime[24];
        if(has_id(catalog,r->id))continue;
        snprintf(size,sizeof(size),"%llu",(unsigned long long)r->size);
        snprintf(mtime,sizeof(mtime),"%llu",(unsigned long long)r->mtime_ns);
        if(!nx_library_uri(r->id,uri)||sqlite_exec_printf(archive,
            "insert or replace into retired values('%s','%q','%q','%s','%s','%q','%q')",NULL,NULL,NULL,
            uri,saved->source,r->path,size,mtime,r->game_id,r->boot_path))goto rollback;
    }
    if(query(archive,"commit"))goto rollback;
    /* In particular, the first commit must survive loss of the directory entry. */
    dir=open(root,O_RDONLY|O_DIRECTORY);
    if(dir>=0){result=fsync(dir);close(dir);}
    goto end;
rollback:
    query(archive,"rollback");
end:
    sqlite_close(archive);
    return result;
}
static int refresh(struct nx_exfat *volume,const struct nx_launch_source *binding,int card_fd)
{
    struct nx_catalog saved={0},catalog={0};struct scan s;
    unsigned pass,first_count=0,published=0;int result=-1,status,initial,interrupted;
    unsigned char *encoded=NULL,*previous=NULL;size_t bytes=0,previous_bytes=0;char *error=NULL;sqlite *db=NULL;struct stat st;
    unsigned core_masks[NX_MAX_RECORDS];
    char marker[1024];
    struct nx_refresh_rows rows={0};
    unsigned restored=0;
    stage="saved catalog";
    status=load(&saved);
    initial=status==1;
    if(initial) {
        strcpy(saved.source,binding->source);
        saved.next_id=card_fd>=0?NX_MMCE_FIRST_ID:binding->usb?NX_LIBRARY_USB_ID:1;
    } else if(status)goto end;
    else if(strcmp(saved.source,binding->source)) {
        if(!binding->usb)goto end;
        volume=NULL;
    }
    stage="database open";
    if(lstat(database,&st)||!S_ISREG(st.st_mode))goto end;
    db=sqlite_open(database,0666,&error);if(!db)goto end;
    sqlite_busy_timeout(db,1000);
    if(refresh_ui)refresh_before(&rows,db,binding->usb?"Nexus USB preview":"Nexus library v2",nx_library_id);
    stage="offline rows";
    if(!volume&&card_fd<0) {
        /* Hide only the USB display rows. Leave games-usb.nxc and its IDs on
         * disk so the next refresh on the original volume restores Favorites. */
        saved.count=0;
        result=nx_library_publish(&saved,binding,query,db,NULL,&published);
        if(!result&&rows.valid)refresh_event(NX_REFRESH_USB,rows.count,0,0);
        goto end;
    }

    catalog=saved;
    catalog.records=calloc(NX_MAX_RECORDS,sizeof(*catalog.records));
    catalog.count=0;
    if(!catalog.records)goto end;
    if(catalog.generation==UINT64_MAX)goto end;
    /* Both complete walks must agree on membership before retiring any ID. */
    for(pass=0;pass<2;pass++) {
        int scan_status;
        stage="explicit source enumeration";
        nx_scan_init(&s.core,&catalog);s.volume=volume;s.saved=pass?NULL:&saved;
        s.card_fd=card_fd;
        if(card_fd>=0)scan_status=nx_mmce_walk(card_fd,found,&s);
        else {
            scan_status=nx_exfat_walk_under(volume,"CD",found,&s);
            if(!scan_status)scan_status=nx_exfat_walk_under(volume,"DVD",found,&s);
        }
        if(scan_status){fprintf(stderr,"Library enumeration status %d after %u records\n",scan_status,catalog.count);goto end;}
        if(pass&&(catalog.count!=first_count||s.core.files!=first_count)) {
            fprintf(stderr,"Library paths changed during refresh; retry once the source is stable.\n");
            goto end;
        }
        first_count=catalog.count;
        refresh_event(NX_REFRESH_PROGRESS,(binding->usb?35:5)+pass*10,0,0);
        if(volume)volume->cached_fat_sector=UINT32_MAX;
    }
    /* Commit the identities of removed rows before dropping them from disk.
     * A failed publication can leave archive copies of active rows. Their IDs
     * remain reserved by the saved catalog and cannot be assigned again. */
    stage="retired catalog identities";
    if(preserve_ids(&catalog,&saved,binding->usb))goto end;
    for(pass=0;pass<catalog.count;pass++) {
        if(rows.valid && !refresh_present(&rows,catalog.records[pass].id) && binding->usb &&
           has_id(&saved,catalog.records[pass].id))restored++;
        core_masks[pass]=nx_library_policy_cores(blocked,catalog.records[pass].game_id);
        if(binding->usb)core_masks[pass]&=NX_CORE_NEUTRINO;
        if(catalog.records[pass].state==NX_DISCOVERED&&!core_masks[pass])catalog.records[pass].state=NX_UNRECOGNIZED;
    }
    if(binding->usb&&initial&&!catalog.count) {
        fprintf(stderr,"Nexus USB: no recognized PS2 ISOs in CD/ or DVD/.\n");
        result=nx_library_publish(&catalog,binding,query,db,NULL,&published);
        if(!result&&rows.valid)refresh_event(NX_REFRESH_USB,0,0,0);
        goto end;
    }
    catalog.generation++;
    stage="catalog encoding";
    if(!initial&&nx_catalog_encode(&saved,&previous,&previous_bytes))goto end;
    nx_catalog_free(&saved);
    if(nx_catalog_encode(&catalog,&encoded,&bytes))goto end;
    /* Publish the authoritative catalog before derived rows. A failed SQL
     * transaction retains previous rows; IDs never get reused. X revalidates. */
    stage="publication";
    if(!path(marker,marker_name))goto end;
    interrupted=lstat(marker,&st)==0;
    if((!interrupted&&errno!=ENOENT)||publish(marker_name,"NXL2\n",5))goto end;
    if(publish(catalog_name,encoded,bytes)||nx_library_publish(&catalog,binding,query,db,core_masks,&published)) {
        /* Restore the previous authoritative snapshot if derived publication
         * fails. Keep the marker (and stop every X) if restoration is uncertain. */
        if(previous&&publish(catalog_name,previous,previous_bytes)==0&&!interrupted)clear_incomplete();
        if(initial) {
            char file[1024];
            if(path(file,catalog_name)&&(unlink(file)==0||errno==ENOENT)&&!interrupted)clear_incomplete();
        }
        goto end;
    }
    if(clear_incomplete())goto end;
    if(refresh_ui) {
        if(rows.valid) {
            if(binding->usb)refresh_event(NX_REFRESH_USB,0,restored,0);
            else refresh_event(NX_REFRESH_PS2,rows.added,rows.count-rows.kept,0);
        }
    } else printf("{\"refreshed\":true,\"generation\":%llu,\"rows\":%u}\n",(unsigned long long)catalog.generation,published);
    result=0;
end:
    if(error)sqlite_freemem(error);
    if(db)sqlite_close(db);
    free(encoded);free(previous);nx_catalog_free(&saved);nx_catalog_free(&catalog);return result;
}
static int launch(struct nx_exfat *volume,const struct nx_hybrid_layout *layout,
                  const struct nx_launch_source *binding,const char *uri,const char *settings)
{
    struct nx_catalog catalog={0};struct nx_launch_request request;uint64_t id;
    char token[NX_LIBRARY_TOKEN_BYTES];int result=-1;
    unsigned i;
    char marker[1024];struct stat st;
    if(!path(marker,marker_name)||lstat(marker,&st)==0||errno!=ENOENT)goto end;
    if(!nx_library_id(uri,&id)||(id>=NX_LIBRARY_USB_ID)!=(binding->usb!=0)||load(&catalog))goto end;
    /* X may retry the saved USB row after reconnecting, even before refresh. */
    if(binding->usb)
        for(i=0;i<catalog.count;i++)
            if(catalog.records[i].id==id&&catalog.records[i].state==NX_MISSING)
                catalog.records[i].state=NX_DISCOVERED;
    if(nx_launch_select(&catalog,id,catalog.generation,binding,&request)!=NX_LAUNCH_OK||
       !nx_library_policy_settings(blocked,request.game_id,settings)||
       nx_launch_resolve_volume(volume,layout,&request)!=NX_LAUNCH_OK||!nx_library_token(&request,settings,token))goto end;
    if(publish("launch",token,strlen(token)+1))goto end;
    result=0;
end:
    nx_catalog_free(&catalog);return result;
}
static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static int usb_layout(const struct nx_reader *reader,struct nx_hybrid_layout *layout)
{
    unsigned char sector[512];
    const unsigned char *entry=sector+446;
    unsigned i;
    if(read_at(reader->context,0,sector,sizeof(sector))||
       sector[510]!=0x55||sector[511]!=0xaa||
       (entry[0]!=0&&entry[0]!=0x80)||entry[4]!=0x07)return -1;
    for(i=16;i<64;i++)if(entry[i])return -1;
    layout->exfat_offset=(uint64_t)le32(entry+8)*512;
    layout->exfat_length=(uint64_t)le32(entry+12)*512;
    if(!layout->exfat_offset||!layout->exfat_length||layout->exfat_offset>=reader->size||
       layout->exfat_length>reader->size-layout->exfat_offset||
       read_at(reader->context,layout->exfat_offset,sector,sizeof(sector))||
       le32(sector+64)!=layout->exfat_offset/512||le32(sector+68)||sector[108]!=9)return -1;
    return 0;
}
static int open_disk(struct disk *disk,const char *device,unsigned usb)
{
    disk->fd=open64(device,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(disk->fd<0)return -1;
#ifdef NX_LIBRARY_HOST_TEST
    {
        struct stat st;
        (void)usb;
        if(!fstat(disk->fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>=0) {
            disk->size=(uint64_t)st.st_size;
            return 0;
        }
    }
#else
    {
        struct nx_linux_metadata m;
        unsigned expected=usb?0x800u+(unsigned)(device[7]-'a')*16:NX_MMCE_INTERNAL_RDEV;
        if(!nx_linux_fstat64_metadata(disk->fd,&m)&&S_ISBLK(m.mode)&&m.rdevice==expected) {
            if(usb) {
                stage="USB SCSI capacity";
                if(!nx_linux_scsi_block_capacity(disk->fd,&disk->size))return 0;
            } else if(!nx_linux_block_capacity(disk->fd,&disk->size))return 0;
        }
    }
#endif
    close(disk->fd);
    disk->fd=-1;
    return -1;
}
static int operate(const char *device,unsigned usb,int argc,char **argv)
{
    struct disk disk;struct nx_reader reader;struct nx_hybrid_layout layout;struct nx_exfat volume;
    struct nx_launch_source binding;
    int result=-1;
    memset(&binding,0,sizeof(binding));binding.usb=usb;
    disk.fd=-1;
#ifndef NX_LIBRARY_HOST_TEST
    /* The dashboard runs as root. Load the retained module on the first USB
     * action so the internal HDD boot never waits for USB enumeration. */
    stage="USB mass-storage module";
    if(usb&&system("/sbin/modprobe usb-storage")!=0)return -1;
#endif
    stage=usb?"USB drive open":"source open";
#ifndef NX_LIBRARY_HOST_TEST
    if(usb) {
        unsigned attempt;
        char node[]="/dev/sda";
        /* The old SCSI layer can assign another minor after a reconnect. */
        for(attempt=0;attempt<13&&disk.fd<0;attempt++) {
            for(node[7]='a';node[7]<='d';node[7]++)
                if(!open_disk(&disk,node,1))break;
            if(disk.fd<0&&attempt<12)usleep(250000);
        }
    } else
#endif
    open_disk(&disk,device,usb);
    if(disk.fd<0)goto offline;
    reader.context=&disk;reader.size=disk.size;reader.read_at=read_at;
    stage=usb?"USB MBR layout":"hybrid layout";
    if(usb?usb_layout(&reader,&layout):nx_hybrid_layout(&reader,&layout))goto offline;
    stage="exFAT volume";
    if(nx_exfat_open(&volume,&reader,layout.exfat_offset,layout.exfat_length))goto offline;
    binding.disk_bytes=disk.size;binding.exfat_offset=layout.exfat_offset;
    binding.exfat_bytes=layout.exfat_length;binding.volume_bytes=volume.length;binding.serial=volume.serial;
    if(usb)snprintf(binding.source,sizeof(binding.source),"nexus-usb@%08x:%llx:%llx:%llx",
        volume.serial,(unsigned long long)layout.exfat_offset,(unsigned long long)layout.exfat_length,
        (unsigned long long)volume.length);
    else snprintf(binding.source,sizeof(binding.source),"nexus-hdd@%08x:%llx",
        volume.serial,(unsigned long long)layout.exfat_offset);
    stage=usb?"USB selected title validation":"selected title validation";
    result=argc==2?refresh(&volume,&binding,-1):launch(&volume,&layout,&binding,argv[2],argv[3]);
    close(disk.fd);
    return result;
offline:
    if(disk.fd>=0)close(disk.fd);
    if(usb&&argc==2)fprintf(stderr,"Nexus USB: unavailable at %s.\n",stage);
    return usb&&argc==2?refresh(NULL,&binding,-1):result;
}
int main(int argc,char **argv)
{
    char lock_path[1024],token_path[1024];
    const char *usb_device="/dev/sda";
    uint64_t selected_id;
    int lock=-1,result=1,usb_enabled,usb_launch;
#ifdef NX_LIBRARY_HOST_TEST
    if(argc<5)return 2;
    source_path=argv[1];root=argv[2];database=argv[3];argc-=3;argv+=3;
    usb_device=getenv("NEXUS_LIBRARY_USB_FIXTURE");
#endif
    refresh_ui=argc==2&&!strcmp(argv[1],"refresh-ui");
    if((argc!=2||(!refresh_ui&&strcmp(argv[1],"refresh")&&strcmp(argv[1],"refresh-card")))&&(argc!=4||strcmp(argv[1],"launch")))return 2;
    if(!path(lock_path,"lock")||!path(token_path,"launch"))return 2;
    lock=open(lock_path,O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0600);
    stage="library lock";
    if(lock<0||flock(lock,LOCK_EX|LOCK_NB))goto end;
    /* Never consume a launch receipt left by a failed validation. */
    if(unlink(token_path)&&errno!=ENOENT)goto end;
#ifndef NX_LIBRARY_HOST_TEST
    /* The card image has no Nexus native receiver for this transport yet. */
    if (argc == 4) { fprintf(stderr, "MMCE test image supports discovery only.\n"); goto end; }
#endif
    stage="runtime capabilities";if(runtime_policy())goto end;
    if(argc==2&&!strcmp(argv[1],"refresh-card")) {
        struct nx_launch_source binding;
        int fd;
        memset(&binding,0,sizeof(binding));strcpy(binding.source,"nexus-mmce");
        catalog_name="games-mmce.nxc";marker_name="incomplete-mmce";
#ifdef NX_LIBRARY_HOST_TEST
        fd=open(source_path,O_RDONLY);
#else
        fd=open64("/dev/hda",O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
#endif
        if(fd<0)goto end;
        result=refresh(NULL,&binding,fd);
        close(fd);
        if(result)fprintf(stderr,"MMCE refresh stopped at %s.\n",stage);
        goto end;
    }
    usb_enabled=NX_LIBRARY_USB_PREVIEW&&usb_device;
    if(!usb_enabled)refresh_event(NX_REFRESH_USB_DISABLED,0,0,0);
    usb_launch=argc==4&&nx_library_id(argv[2],&selected_id)&&selected_id>=NX_LIBRARY_USB_ID;
    if(!usb_launch) {
        result=operate(source_path,0,argc,argv);
        if(argc==2)refresh_event(NX_REFRESH_PROGRESS,30,0,0);
        if(result)fprintf(stderr,"Nexus HDD library action stopped at %s; saved rows retained.\n",stage);
    }
    if(usb_enabled&&(usb_launch||argc==2)) {
        int usb_result;
        catalog_name="games-usb.nxc";marker_name="incomplete-usb";
        /* USB currently uses Neutrino and physical memory cards. */
        if(usb_launch)argv[3]="NX1000";
        usb_result=operate(usb_device,1,argc,argv);
        if(usb_result)fprintf(stderr,"Nexus USB library action stopped at %s; saved rows retained.\n",stage);
        if(usb_launch||usb_result)result=usb_result;
    }
end:
    if(lock>=0)close(lock);
    return result?1:0;
}
