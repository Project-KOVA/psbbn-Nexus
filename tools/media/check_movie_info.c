/* SPDX-License-Identifier: MIT */
/* Exercise the signed UI's start/sync contract and packed sprintf format. */
#include <assert.h>
#include "../../src/media/movie_collection.c"

static int output[32], h, m, s, seconds;
static const char *uri;
static uint64_t bytes;
static int stock_starts, stock_syncs;
int amx_GetAddr(void *amx,int id,int **value)
{
    (void)amx;
    int *addresses[]={NULL,output,&h,&m,&s,output};
    if (id<1 || id>5) return 1;
    *value=addresses[id];
    return 0;
}
int amx_StrLen(const int *p,int *n) { (void)p; *n=(int)strlen(uri); return 0; }
int amx_GetString(char *dest,const int *p) { (void)p; strcpy(dest,uri); return 0; }
int nx_movie_collection_run(unsigned slot) { (void)slot; abort(); }
int nx_movie_collection_play(unsigned slot,void *stock,native play,void *amx,int *args)
{ (void)slot;(void)stock;(void)play;(void)amx;(void)args;abort(); }
int nx_movie_collection_size(unsigned slot,uint64_t *out)
{
    assert(slot==(NX_MOVIE_SCAN_FLAG|7)); *out=bytes; return 0;
}
int nx_movie_collection_duration(unsigned slot) { assert(slot==(NX_MOVIE_SCAN_FLAG|7)); return seconds; }
static int stock_start(void *a,int *b) { (void)a;(void)b; ++stock_starts; return 4; }
static int stock_sync(void *a,int *b) { (void)a;(void)b; ++stock_syncs; return 5; }
static void check_label(const char *label)
{
    for (unsigned i=0;i<=strlen(label);i++)
        assert((((unsigned)output[i/4]>>(24-8*(i%4)))&255)==(unsigned char)label[i]);
}
int main(void)
{
    int start[]={4,1}, sync[]={12,2,3,4};
    void *amx=output;
    time_start=stock_start; time_sync=stock_sync;
    uri=NX_MOVIE_ENTRY_URI "/nxv-00000007.psm";
    bytes=217206;
    nexusMovieInfoSize(amx,1,5,128); check_label("217206 B");
    bytes=UINT64_C(5368709123);
    nexusMovieInfoSize(amx,1,5,128); check_label("5368709123 B");
    seconds=3664;
    assert(movie_time_start(amx,start)>0 && movie_time_sync(amx,sync)>0 && h==1 && m==1 && s==4);
    seconds=-1;
    assert(movie_time_start(amx,start)<0 && movie_time_sync(amx,sync)<0);
    assert(!stock_starts && !stock_syncs);
    uri="pfs:/__contents/contents/video/album/stock.psm";
    assert(movie_time_start(amx,start)==4 && movie_time_sync(amx,sync)==5);
    assert(stock_starts==1 && stock_syncs==1);
    memset(output,0,sizeof(output)); nexusMovieInfoSize(amx,1,5,128); assert(!output[0]);
    puts("Managed size, duration, unavailable duration and stock callback routing passed.");
}
