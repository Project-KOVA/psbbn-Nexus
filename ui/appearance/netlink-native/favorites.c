/* SPDX-License-Identifier: MIT. Alternate two small records on a formatted PS2 card. */
#include "favorites.h"
#include <libmc.h>
#include <loadfile.h>
#include <string.h>
#include <zlib.h>

typedef struct { unsigned magic, sequence; Favorites list; unsigned crc; } Record;
static const char *paths[] = {"/NETLINK-FAV-A", "/NETLINK-FAV-B"};
static int initialized, manager_loaded, server_loaded;

static int complete(int dispatch)
{
    int result = -100;
    if (dispatch < 0 || mcSync(MC_WAIT, NULL, &result) < 0) return -100;
    return result;
}

static int card_ready(void)
{
    if (!initialized) {
        if (!manager_loaded) manager_loaded=SifLoadModule("rom0:MCMAN",0,NULL)>=0;
        if (!manager_loaded) return 0;
        if (!server_loaded) server_loaded=SifLoadModule("rom0:MCSERV",0,NULL)>=0;
        if (!server_loaded) return 0;
        if (mcInit(MC_TYPE_MC) < 0) return 0;
        initialized = 1;
    }
    int type=0, formatted=0;
    int status=complete(mcGetInfo(0,0,&type,NULL,&formatted));
    return (status==0 || status==sceMcResChangedCard) && type==MC_TYPE_PS2 && formatted;
}

static unsigned checksum(const Record *r)
{
    return crc32(0,(const Bytef *)r,sizeof(*r)-sizeof(r->crc));
}

static int read_slot(int slot, Record *r)
{
    int fd=complete(mcOpen(0,0,paths[slot],1));
    if (fd==sceMcResNoEntry) return 0;
    if (fd<0) return -1;
    int n=complete(mcRead(fd,r,sizeof(*r)));
    int closed=complete(mcClose(fd));
    if (closed<0 || n<0) return -1;
    if (n!=(int)sizeof(*r) || r->magic!=0x31464c4e || r->list.count>FAVORITE_LIMIT ||
        checksum(r)!=r->crc) return 0;
    return 1;
}

static int latest(Record *r,int *slot)
{
    if (!card_ready()) return 0;
    Record a,b;
    int has_a=read_slot(0,&a),has_b=read_slot(1,&b);
    if (has_a<0 || has_b<0) return 0;
    *slot=-1;
    if (has_a) { *r=a; *slot=0; }
    if (has_b && (!has_a || (int)(b.sequence-a.sequence)>0)) { *r=b; *slot=1; }
    if (*slot<0) memset(r,0,sizeof(*r));
    return 1;
}

int favorites_contains(const Favorites *list,unsigned key)
{
    for (unsigned i=0;i<list->count;++i)
        if (list->keys[i]==key) return 1;
    return 0;
}

int favorites_load(Favorites *list)
{
    Record r;
    int slot;
    if (!latest(&r,&slot)) return 0;
    *list=r.list;
    return 1;
}

int favorites_save(const FavoriteChange *changes,unsigned count,Favorites *list)
{
    Record r;
    int slot;
    if (!latest(&r,&slot)) return 0;
    for (unsigned c=0;c<count;++c) {
        unsigned key=changes[c].key;
        int add=changes[c].add;
        unsigned i=0;
        while (i<r.list.count && r.list.keys[i]!=key) ++i;
        if (add && i==r.list.count) {
            if (i==FAVORITE_LIMIT) return 0;
            r.list.keys[r.list.count++]=key;
        } else if (!add && i<r.list.count) {
            r.list.keys[i]=r.list.keys[--r.list.count];
        }
    }
    r.magic=0x31464c4e;
    ++r.sequence;
    r.crc=checksum(&r);
    int target=slot==0 ? 1 : 0;
    int fd=complete(mcOpen(0,0,paths[target],2|sceMcFileCreateFile));
    if (fd<0) return 0;
    int n=complete(mcWrite(fd,&r,sizeof(r)));
    int closed=complete(mcClose(fd));
    Record verify;
    if (n!=(int)sizeof(r) || closed<0 || read_slot(target,&verify)!=1 ||
        memcmp(&r,&verify,sizeof(r))) return 0;
    *list=r.list;
    return 1;
}
