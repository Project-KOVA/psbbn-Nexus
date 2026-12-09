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
#define PSM_TIM2_OFFSET 144
#define PSM_PIXELS_OFFSET 208
#define COVER_READ_CHUNK 65536u
#define COVER_SUFFIX ".nxcover"
#define COVER_TRAILER_BYTES 20
#define MOVIE_INFO_BYTES 8
#define ENTRY_BYTES (NX_MOVIE_PSM_HEADER_BYTES+MOVIE_INFO_BYTES+NX_MOVIE_RECORD_BYTES)
static const char *database=NX_MOVIE_CATALOG, *folder=NX_MOVIE_ENTRIES;
static const char *thumbnail=NX_MOVIE_DIR "/Motion.psm", *disk_path=NX_MMCE_INTERNAL_PATH;
int nx_movie_supported(const struct nx_reader *);
int nx_movie_psm_supported(const struct nx_reader *);

struct cover_file {
    char movie[sizeof(((struct nx_movie_record *)0)->path)];
    struct nx_exfat_file file;
};

struct movie_artwork {
    const unsigned char *header;
    unsigned char stamp[8];
    size_t stamp_size;
    int from_cover;
};

struct scan {
    sqlite *db;
    int fd, dir, io_error, legacy, migrated;
    unsigned next_slot,added,updated,skipped;
    struct nx_exfat volume;
    struct nx_exfat_cursor cursor;
    struct cover_file *covers;
    size_t cover_count, cover_capacity;
    unsigned char *cover_data;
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

static uint32_t crc32(const unsigned char *data,size_t size)
{
    uint32_t crc=~0u;
    size_t i;
    unsigned bit;
    for (i=0;i<size;i++) {
        crc^=data[i];
        for (bit=0;bit<8;bit++) crc=(crc>>1)^(0xedb88320u&(0u-(crc&1)));
    }
    return ~crc;
}

static uint32_t little32(const unsigned char *p)
{
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}

static int by_movie(const void *a,const void *b)
{
    const struct cover_file *left=a,*right=b;
    return strcmp(left->movie,right->movie);
}

static int collect_cover(void *context,const char *path,const struct nx_exfat_file *file)
{
    struct scan *s=context;
    struct cover_file *item;
    size_t length=strlen(path), suffix=sizeof(COVER_SUFFIX)-1;
    if (length<=suffix+4 || strcasecmp(path+length-suffix-4,".mp4" COVER_SUFFIX) ||
        file->length!=NX_MOVIE_PSM_HEADER_BYTES+COVER_TRAILER_BYTES ||
        file->valid_length!=file->length || length-suffix>=sizeof(item->movie)) return NX_EX_OK;
    if (s->cover_count==s->cover_capacity) {
        size_t capacity=s->cover_capacity?s->cover_capacity*2:32;
        item=realloc(s->covers,capacity*sizeof(*item));
        if (!item) return NX_EX_IO;
        s->covers=item;
        s->cover_capacity=capacity;
    }
    item=&s->covers[s->cover_count++];
    memcpy(item->movie,path,length-suffix);
    item->movie[length-suffix]=0;
    item->file=*file;
    return NX_EX_OK;
}

/* The sidecar contains the stock header, then NXC1, the source size and
 * prefix CRC, and a CRC over the indexed pixels and palette, all LE. */
static int load_cover(struct scan *s,const struct nx_movie_record *movie,struct movie_artwork *art)
{
    const struct cover_file *found;
    struct cover_file key;
    struct nx_exfat_cursor cursor;
    const unsigned char *trailer;
    uint32_t checksum;
    if (!s->cover_count) return NX_EX_OK;
    strcpy(key.movie,movie->path);
    found=bsearch(&key,s->covers,s->cover_count,sizeof(*s->covers),by_movie);
    if (!found) return NX_EX_OK;
    if (!s->cover_data) {
        s->cover_data=malloc(NX_MOVIE_PSM_HEADER_BYTES+COVER_TRAILER_BYTES);
        if (!s->cover_data) return NX_EX_IO;
    }
    nx_exfat_cursor_init(&cursor,&found->file);
    if (nx_exfat_cursor_read(&s->volume,&cursor,0,s->cover_data,COVER_READ_CHUNK) ||
        nx_exfat_cursor_read(&s->volume,&cursor,COVER_READ_CHUNK,s->cover_data+COVER_READ_CHUNK,
                             NX_MOVIE_PSM_HEADER_BYTES+COVER_TRAILER_BYTES-COVER_READ_CHUNK))
        return NX_EX_IO;
    trailer=s->cover_data+NX_MOVIE_PSM_HEADER_BYTES;
    if (memcmp(trailer,"NXC1",4) || little32(trailer+4)!=(uint32_t)movie->bytes ||
        little32(trailer+8)!=(uint32_t)(movie->bytes>>32) || little32(trailer+12)!=movie->crc)
        return NX_EX_OK;
    checksum=crc32(s->cover_data+PSM_PIXELS_OFFSET,NX_MOVIE_PSM_HEADER_BYTES-PSM_PIXELS_OFFSET);
    if (checksum!=little32(trailer+16)) return NX_EX_OK;
    art->header=s->cover_data;
    art->from_cover=1;
    memcpy(art->stamp,trailer,4);
    memcpy(art->stamp+4,trailer+16,4);
    art->stamp_size=8;
    return NX_EX_OK;
}

static int artwork_stale(const char *path,off_t size,const struct movie_artwork *art)
{
    FILE *entry;
    unsigned char stamp[8];
    int matches;
    if (size!=(off_t)(ENTRY_BYTES+art->stamp_size)) return 1;
    if (!art->from_cover) return 0;
    entry=fopen(path,"rb");
    if (!entry) return -1;
    matches=!fseek(entry,NX_MOVIE_PSM_HEADER_BYTES+MOVIE_INFO_BYTES,SEEK_SET) &&
        fread(stamp,1,art->stamp_size,entry)==art->stamp_size &&
        !memcmp(stamp,art->stamp,art->stamp_size);
    if (ferror(entry)) { fclose(entry); return -1; }
    fclose(entry);
    return !matches;
}

static void entry_name(char *out,unsigned slot) { sprintf(out,"nxv-%08u.psm",slot); }

static int entry_path(char *out,size_t size,unsigned slot)
{
    char name[32];
    entry_name(name,slot);
    return snprintf(out,size,"%s/%s",folder,name)>=(int)size?-1:0;
}

/* Immutable generations let the SQLite transaction switch both the catalog row
 * and the playback record together. The signed thumbnail reader uses the header. */
static int write_entry(struct scan *s,const struct nx_movie_record *record,const char *title,
                       int duration,const struct movie_artwork *art,const char *restore_path)
{
    unsigned char buf[4096]; char path[1024];
    FILE *in,*out; int fd,ok=0,embedded_art=0; size_t n,total=0;
    in=fopen(thumbnail,"rb");
    if (!in) return -1;
    do {
        if (s->next_slot>=99999999) { fclose(in); return -1; }
        if (entry_path(path,sizeof(path),++s->next_slot)) { fclose(in); return -1; }
        fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0644);
    } while (fd<0 && errno==EEXIST);
    if (fd<0) { fclose(in); return -1; }
    out=fdopen(fd,"wb");
    if (!out) { close(fd); fclose(in); unlink(path); return -1; }
    while ((n=fread(buf,1,sizeof(buf),in))!=0) {
        if (n>NX_MOVIE_PSM_HEADER_BYTES-total) break;
        if (!total) {
            size_t len=strlen(title);
            if (n<PSM_PIXELS_OFFSET || memcmp(buf,"PS2S",4)) break;
            /* Keep the trusted header and only copy pixels and palette from a
             * source with the same TIM2 layout as the installed template. */
            embedded_art=art->header && !memcmp(buf+PSM_TIM2_OFFSET,art->header+PSM_TIM2_OFFSET,
                                               PSM_PIXELS_OFFSET-PSM_TIM2_OFFSET);
            if (len>63) { len=63; while (len && ((unsigned char)title[len]&0xc0)==0x80) len--; }
            memset(buf+80,0,64); memcpy(buf+80,title,len);
        }
        if (embedded_art) {
            size_t start=total?0:PSM_PIXELS_OFFSET;
            if (art->from_cover) memcpy(buf+start,art->header+total+start,n-start);
            else if (movie_read(s,total+start,buf+start,n-start)) break;
        }
        if (fwrite(buf,1,n,out)!=n) break;
        total+=n;
    }
    /* Record the artwork before the playback record. Its position
     * relative to EOF, and the fixed offset of NXI1, stay compatible with RC8. */
    if (total==NX_MOVIE_PSM_HEADER_BYTES && feof(in) && !ferror(in) &&
        fwrite("NXI1",1,4,out)==4 && fwrite(&duration,1,4,out)==4 &&
        (!art->stamp_size || fwrite(art->stamp,1,art->stamp_size,out)==art->stamp_size) &&
        fwrite(record,1,NX_MOVIE_RECORD_BYTES,out)==NX_MOVIE_RECORD_BYTES && !fflush(out) && !fsync(fd)) ok=1;
    if (fclose(out)) ok=0;
    fclose(in);
    /* Restore an unchanged movie at its existing URI once the file is complete. */
    if (ok && restore_path && rename(path,restore_path)) ok=0;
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
    struct movie_artwork art={0};
    unsigned char prefix[4096]; unsigned n; char signature[112],alias[32];
    const char *title=strrchr(path,'/'),*ext=strrchr(path,'.');
    int slot,duration,psm,changed,rebuild=0; char date[16],installed[1024];
    if (!ext) return NX_EX_OK;
    psm=!strcasecmp(ext,".psm");
    if (!psm && strcasecmp(ext,".mp4")) return NX_EX_OK;
    if (!file->length || file->length!=file->valid_length || strlen(path)>=sizeof(r.path)) { s->skipped++; return NX_EX_OK; }
    memset(&r,0,sizeof(r)); memcpy(r.magic,"NXV1",4); strcpy(r.path,path);
    r.serial=s->volume.serial; r.bytes=file->length; r.modified=file->modified_token;
    nx_exfat_cursor_init(&s->cursor,file);
    n=r.bytes<sizeof(prefix)?(unsigned)r.bytes:sizeof(prefix);
    if (movie_read(s,0,prefix,n)) return NX_EX_IO;
    r.crc=crc32(prefix,n);
    if (psm) {
        art.header=prefix;
        memcpy(art.stamp,"NXA1",4);
        art.stamp_size=4;
    } else if (load_cover(s,&r,&art)!=NX_EX_OK) return NX_EX_IO;
    snprintf(signature,sizeof(signature),"%08x-%llu-%llu-%08x",r.serial,
             (unsigned long long)r.bytes,(unsigned long long)r.modified,r.crc);
    memset(&old,0,sizeof(old));
    if (sqlite_exec_printf(s->db,"SELECT slot,signature FROM NexusMovieFile WHERE path='%q'",existing_row,&old,NULL,path)) return NX_EX_BAD;
    slot=old.slot;
    changed=!slot || strcmp(signature,old.signature);
    if (!changed) {
        struct stat st;
        if (entry_path(installed,sizeof(installed),slot)) return NX_EX_IO;
        if (lstat(installed,&st)) {
            if (errno!=ENOENT) return NX_EX_IO;
            rebuild=1;
        } else {
            if (!S_ISREG(st.st_mode)) return NX_EX_IO;
            rebuild=artwork_stale(installed,st.st_size,&art);
            if (rebuild<0) return NX_EX_IO;
        }
    }
    creation_date(file,date);
    if (changed || rebuild) {
        reader.context=s; reader.read_at=movie_read; reader.size=r.bytes;
        if (!(psm?nx_movie_psm_supported(&reader):nx_movie_supported(&reader))) {
            s->skipped++; return s->io_error?NX_EX_IO:NX_EX_OK;
        }
        title=title?title+1:path;
        duration=psm?-1:nx_movie_duration(&reader);
        if (s->io_error || write_entry(s,&r,title,duration,&art,rebuild?installed:NULL)) return NX_EX_IO;
    }
    if (changed) {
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
        if (rebuild) s->updated++;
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
    if (nx_exfat_walk_under(&s->volume,"Movies",collect_cover,s)!=NX_EX_OK) return -1;
    if (s->cover_count) qsort(s->covers,s->cover_count,sizeof(*s->covers),by_movie);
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
    free(s.covers);
    free(s.cover_data);
    return result;
}
