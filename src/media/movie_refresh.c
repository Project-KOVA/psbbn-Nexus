/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "movie_bundle.h"
#include "nexus_mmce_internal.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "sqlite.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#define NX_REFRESH_WORKER
#include "nexus_refresh.h"

#define ALBUM "HDD Movies"
#define LEGACY_ALBUM "Nexus HDD Test"
#define LEGACY_ROW "uri='" NX_MOVIE_SAMPLE_URI "' AND album_name='" LEGACY_ALBUM "' AND title='Motion.mp4' AND content_type=260"
#define ALBUM_ID ALBUM NX_MOVIE_ENTRY_URI
#define MOVIE_COLUMNS "(title,album_name,create_date,uri,album_id,content_type,content_subtype,content_attr,table_version)"
static const char *database=NX_MOVIE_CATALOG, *folder=NX_MOVIE_ENTRIES;
static const char *thumbnail=NX_MOVIE_DIR "/Motion.psm", *disk_path=NX_MMCE_INTERNAL_PATH;
int nx_movie_supported(const struct nx_reader *);
int nx_movie_psm_supported(const struct nx_reader *);

struct scan {
    sqlite *db;
    int fd, dir, io_error, legacy, migrated;
    unsigned next_slot,added,updated,skipped;
    struct nx_exfat volume;
    struct nx_exfat_cursor cursor;
};

static int integer(void *dest,int n,char **v,char **names)
{
    (void)names;
    if (n!=1) return 1;
    *(int *)dest=v[0]?atoi(v[0]):0;
    return 0;
}

static int disk_read(void *ctx,uint64_t at,void *buf,size_t size)
{
    struct scan *s=ctx;
    while (size) {
        ssize_t n=pread64(s->fd,buf,size,(off64_t)at);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return -1;
        at+=n; buf=(char *)buf+n; size-=n;
    }
    return 0;
}

static int open_disk(struct scan *s)
{
    unsigned long long bytes;
    struct nx_reader r; struct nx_hybrid_layout layout;
    s->fd=open64(disk_path,O_RDONLY|O_NOFOLLOW);
    if (s->fd<0) return -1;
#ifdef NX_MOVIE_HOST
    { struct stat64 st; if (fstat64(s->fd,&st) || !S_ISREG(st.st_mode)) return -1; bytes=st.st_size; }
#else
    { struct nx_linux_metadata m;
      if (nx_linux_fstat64_metadata(s->fd,&m) || !S_ISBLK(m.mode) || m.rdevice!=NX_MMCE_INTERNAL_RDEV ||
          nx_linux_block_capacity(s->fd,&bytes)) return -1; }
#endif
    r.context=s; r.read_at=disk_read; r.size=bytes;
    return nx_hybrid_layout(&r,&layout) || nx_exfat_open(&s->volume,&r,layout.exfat_offset,layout.exfat_length);
}

static int movie_read(void *ctx,uint64_t at,void *buf,size_t size)
{
    struct scan *s=ctx;
    if (nx_exfat_cursor_read(&s->volume,&s->cursor,at,buf,size)) { s->io_error=1; return -1; }
    return 0;
}

static void entry_name(char *out,unsigned slot) { sprintf(out,"nxv-%08u.psm",slot); }

/* Immutable generations let the SQLite transaction switch both the catalog row
 * and the playback record together. The signed thumbnail reader uses the header. */
static int write_entry(struct scan *s,const struct nx_movie_record *record,const char *title, int duration)
{
    unsigned char buf[4096]; char name[32],path[1024];
    FILE *in,*out; int fd,ok=0; size_t n,total=0;
    in=fopen(thumbnail,"rb");
    if (!in) return -1;
    do {
        if (s->next_slot>=99999999) { fclose(in); return -1; }
        entry_name(name,++s->next_slot);
        if (snprintf(path,sizeof(path),"%s/%s",folder,name)>=(int)sizeof(path)) { fclose(in); return -1; }
        fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0644);
    } while (fd<0 && errno==EEXIST);
    if (fd<0) { fclose(in); return -1; }
    out=fdopen(fd,"wb");
    if (!out) { close(fd); fclose(in); unlink(path); return -1; }
    while ((n=fread(buf,1,sizeof(buf),in))!=0) {
        if (!total) {
            size_t len=strlen(title);
            if (n<144 || memcmp(buf,"PS2S",4)) break;
            if (len>63) { len=63; while (len && ((unsigned char)title[len]&0xc0)==0x80) len--; }
            memset(buf+80,0,64); memcpy(buf+80,title,len);
        }
        if (fwrite(buf,1,n,out)!=n) break;
        total+=n;
    }
    if (total==66768 && feof(in) && !ferror(in) &&
        fwrite("NXI1",1,4,out)==4 && fwrite(&duration,1,4,out)==4 &&
        fwrite(record,1,NX_MOVIE_RECORD_BYTES,out)==NX_MOVIE_RECORD_BYTES && !fflush(out) && !fsync(fd)) ok=1;
    if (fclose(out)) ok=0;
    fclose(in);
    if (!ok) unlink(path);
    return ok?0:-1;
}

struct existing { int slot; char signature[112]; };

static void creation_date(const struct nx_exfat_file *file, char date[16])
{
    unsigned stamp=file->created_datetime, year=1980+(stamp>>25);
    unsigned month=(stamp>>21)&15, day=(stamp>>16)&31, hour=(stamp>>11)&31;
    unsigned minute=(stamp>>5)&63, second=(stamp&31)*2+(file->created_10ms>=100);
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned leap=month==2 && !(year%4) && (year%100 || !(year%400));
    date[0]=0;
    if (!month || month>12 || !day || hour>23 || minute>59 || second>59 || file->created_10ms>199) return;
    if (day<=days[month-1]+leap) snprintf(date,16,"%04u%02u%02u%02u%02u%02u",year,month,day,hour,minute,second);
}
static int existing_row(void *dest,int n,char **v,char **names)
{
    struct existing *old=dest;
    (void)names;
    if (n!=2 || !v[0] || !v[1] || strlen(v[1])>=sizeof(old->signature)) return 1;
    old->slot=atoi(v[0]); strcpy(old->signature,v[1]);
    return old->slot<=0 || old->slot>99999999;
}

static int visit(void *ctx,const char *path,const struct nx_exfat_file *file)
{
    struct scan *s=ctx;
    struct existing old; struct nx_movie_record r; struct nx_reader reader;
    unsigned char prefix[4096]; unsigned i,b,n; char signature[112],alias[32];
    const char *title=strrchr(path,'/'),*ext=strrchr(path,'.');
    int slot,duration,psm; char date[16];
    if (!ext) return NX_EX_OK;
    psm=!strcasecmp(ext,".psm");
    if (!psm && strcasecmp(ext,".mp4")) return NX_EX_OK;
    if (!file->length || file->length!=file->valid_length || strlen(path)>=sizeof(r.path)) { s->skipped++; return NX_EX_OK; }
    memset(&r,0,sizeof(r)); memcpy(r.magic,"NXV1",4); strcpy(r.path,path);
    r.serial=s->volume.serial; r.bytes=file->length; r.modified=file->modified_token;
    nx_exfat_cursor_init(&s->cursor,file);
    n=r.bytes<sizeof(prefix)?(unsigned)r.bytes:sizeof(prefix);
    if (movie_read(s,0,prefix,n)) return NX_EX_IO;
    r.crc=~0u;
    for (i=0;i<n;i++){ r.crc^=prefix[i]; for(b=0;b<8;b++) r.crc=(r.crc>>1)^(0xedb88320u&(0u-(r.crc&1))); }
    r.crc^=~0u;
    snprintf(signature,sizeof(signature),"%08x-%llu-%llu-%08x",r.serial,
             (unsigned long long)r.bytes,(unsigned long long)r.modified,r.crc);
    memset(&old,0,sizeof(old));
    if (sqlite_exec_printf(s->db,"SELECT slot,signature FROM NexusMovieFile WHERE path='%q'",existing_row,&old,NULL,path)) return NX_EX_BAD;
    slot=old.slot;
    creation_date(file,date);
    if (!slot || strcmp(signature,old.signature)) {
        reader.context=s; reader.read_at=movie_read; reader.size=r.bytes;
        if (!(psm?nx_movie_psm_supported(&reader):nx_movie_supported(&reader))) {
            s->skipped++; return s->io_error?NX_EX_IO:NX_EX_OK;
        }
        title=title?title+1:path;
        duration=psm?-1:nx_movie_duration(&reader);
        if (s->io_error || write_entry(s,&r,title,duration)) return NX_EX_IO;
        if (slot) {
            entry_name(alias,slot);
            if (sqlite_exec_printf(s->db,"DELETE FROM sce_movie WHERE album_id='" ALBUM_ID "' AND uri='" NX_MOVIE_ENTRY_URI "/%s'",NULL,NULL,NULL,alias)) return NX_EX_BAD;
            s->updated++;
        } else if (s->legacy && !strcmp(path,NX_MOVIE_EXFAT_SAMPLE)) s->migrated=1;
        else s->added++;
        slot=s->next_slot; entry_name(alias,slot);
        if (sqlite_exec_printf(s->db,"INSERT OR REPLACE INTO NexusMovieFile VALUES('%q',%d,'%q','" NX_MOVIE_ENTRY_URI "/%s');"
                "INSERT INTO sce_movie " MOVIE_COLUMNS " VALUES('%q','" ALBUM "','%q','" NX_MOVIE_ENTRY_URI "/%s','" ALBUM_ID "',260,0,0,512)",
                NULL,NULL,NULL,path,slot,signature,alias,title,date,alias)) return NX_EX_BAD;
    } else {
        entry_name(alias,slot);
        if (sqlite_exec_printf(s->db,"UPDATE sce_movie SET create_date='%q' WHERE uri='" NX_MOVIE_ENTRY_URI
                "/%s' AND create_date!='%q'",NULL,NULL,NULL,date,alias,date)) return NX_EX_BAD;
    }
    return sqlite_exec_printf(s->db,"INSERT INTO NexusMovieSeen VALUES(%d)",NULL,NULL,NULL,slot)?NX_EX_BAD:NX_EX_OK;
}

/* Only generated entry names in the dedicated folder are eligible for cleanup. */
static void clean_entries(struct scan *s)
{
    DIR *d=opendir(folder); struct dirent *e;
    if (!d) return;
    while ((e=readdir(d))!=NULL) {
        char name[32],path[1024]; int slot,keep=0;
        if (sscanf(e->d_name,"nxv-%8d.psm",&slot)!=1 || slot<=0) continue;
        entry_name(name,(unsigned)slot);
        if (strcmp(name,e->d_name) || sqlite_exec_printf(s->db,"SELECT count(*) FROM NexusMovieFile WHERE slot=%d",integer,&keep,NULL,slot)) continue;
        if (!keep && snprintf(path,sizeof(path),"%s/%s",folder,name)<(int)sizeof(path)) unlink(path);
    }
    closedir(d);
}

static int refresh(struct scan *s)
{
    int schema=0,marked=0,removed=0,last=0,albums=0,rows=0;
    sqlite *db=s->db;
    refresh_event(NX_REFRESH_PROGRESS,10,0,0);
    if (open_disk(s) || sqlite_exec(db,"BEGIN",NULL,NULL,NULL)) return -1;
    if (sqlite_exec(db,"SELECT count(*) FROM sqlite_master WHERE name='NexusMovieFile'",integer,&schema,NULL) ||
        (!schema && sqlite_exec(db,"CREATE TABLE NexusMovieFile(path TEXT PRIMARY KEY, slot INTEGER UNIQUE, signature TEXT, uri TEXT UNIQUE)",NULL,NULL,NULL)) ||
        sqlite_exec(db,"CREATE TEMP TABLE NexusMovieSeen(slot INTEGER PRIMARY KEY)",NULL,NULL,NULL) ||
        sqlite_exec(db,"SELECT max(slot) FROM NexusMovieFile",integer,&last,NULL) ||
        sqlite_exec(db,"SELECT count(*) FROM sqlite_master WHERE name='NexusMovieSampleV1'",integer,&marked,NULL) ||
        (marked && sqlite_exec(db,"SELECT count(*) FROM sce_movie WHERE " LEGACY_ROW,integer,&s->legacy,NULL))) return -1;
    s->next_slot=last;
    /* A stopped scan can leave unreferenced files. Reclaim them before new
     * allocations so a full filesystem can recover on the next refresh. */
    clean_entries(s);
    refresh_event(NX_REFRESH_PROGRESS,25,0,0);
    if (nx_exfat_walk_under(&s->volume,"Movies",visit,s)!=NX_EX_OK) return -1;
    refresh_event(NX_REFRESH_PROGRESS,75,0,0);
    if (sqlite_exec(db,"SELECT count(*) FROM NexusMovieFile WHERE slot NOT IN (SELECT slot FROM NexusMovieSeen)",integer,&removed,NULL) ||
        sqlite_exec(db,"DELETE FROM sce_movie WHERE album_id='" ALBUM_ID "' AND uri IN (SELECT uri FROM NexusMovieFile WHERE slot NOT IN (SELECT slot FROM NexusMovieSeen));"
                       "DELETE FROM NexusMovieFile WHERE slot NOT IN (SELECT slot FROM NexusMovieSeen)",NULL,NULL,NULL)) return -1;
    if (s->legacy) {
        if (sqlite_exec(db,"DELETE FROM sce_movie WHERE " LEGACY_ROW ";"
            "DELETE FROM sce_movie WHERE uri='" NX_MOVIE_ALBUM_URI "' AND content_type=0 AND album_name='" LEGACY_ALBUM "' AND 0="
            "(SELECT count(*) FROM sce_movie WHERE album_id='" LEGACY_ALBUM NX_MOVIE_ALBUM_URI "' AND content_type<>0)",NULL,NULL,NULL)) return -1;
        if (!s->migrated) removed++;
    }
    if (sqlite_exec(db,"SELECT count(*) FROM NexusMovieFile",integer,&rows,NULL) ||
        sqlite_exec(db,"SELECT count(*) FROM sce_movie WHERE uri='" NX_MOVIE_ENTRY_URI "' AND album_id='" ALBUM_ID "' AND content_type=0",integer,&albums,NULL)) return -1;
    if (rows && !albums && sqlite_exec(db,"INSERT INTO sce_movie " MOVIE_COLUMNS
        " VALUES('" ALBUM "','" ALBUM "',20261203000100,'" NX_MOVIE_ENTRY_URI "','" ALBUM_ID "',0,0,128,512)",NULL,NULL,NULL)) return -1;
    if (!rows && albums && sqlite_exec(db,"DELETE FROM sce_movie WHERE album_id='" ALBUM_ID "' AND uri='" NX_MOVIE_ENTRY_URI "' AND content_type=0",NULL,NULL,NULL)) return -1;
    refresh_event(NX_REFRESH_PROGRESS,90,0,0);
    if (fsync(s->dir)) return -1;
    /* Persist ext2 file allocations before committing references to them. */
    if (s->added || s->updated || s->migrated) sync();
    if (sqlite_exec(db,"COMMIT",NULL,NULL,NULL)) return -1;
    clean_entries(s);
    refresh_event(NX_REFRESH_MOVIES_UPDATED,s->updated,0,0);
    refresh_event(NX_REFRESH_MOVIES,s->added,removed,s->skipped);
    return 0;
}

int main(int argc,char **argv)
{
    struct scan s; struct stat st; int result=1;
    /* The previous Sony launcher calls this path with no arguments at boot. */
    if (argc==1) return 0;
#ifdef NX_MOVIE_HOST
    if (argc!=6) return 2;
    database=argv[2]; folder=argv[3]; disk_path=argv[4]; thumbnail=argv[5];
#else
    if (argc!=2) return 2;
#endif
    if (strcmp(argv[1],"refresh-ui")) return 2;
    refresh_ui=1; memset(&s,0,sizeof(s)); s.fd=-1;
    if (lstat(database,&st) || !S_ISREG(st.st_mode) || !st.st_size ||
        (mkdir(folder,0755) && errno!=EEXIST)) return 1;
    s.dir=open(folder,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if (s.dir<0) return 1;
    if (!flock(s.dir,LOCK_EX|LOCK_NB)) {
        s.db=sqlite_open(database,0,NULL);
        if (s.db) { result=refresh(&s)!=0; sqlite_close(s.db); }
    }
    if (s.fd>=0) close(s.fd);
    close(s.dir);
    return result;
}
