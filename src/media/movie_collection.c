/* SPDX-License-Identifier: MIT */
/* Proxy for the stock AMX movie module. Only a registered Nexus URI is
 * handled here. The stock module owns the native table, playlist and UI. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef int (*native)(void *, int *);
struct entry { const char *name; native call; };
/* The verified stock table is 72 bytes, nine pairs including its sentinel. */
static struct entry movie_natives[9];
/* Every stock module exports a symbol named FuncTable. The loader requests
 * this alias by handle. All writes must address the private array. */
extern struct entry FuncTable[9] __attribute__((alias("movie_natives")));
static void *stock;
static void (*stock_exit)(void);
static native clear_list, add, play, list_count;
static unsigned capacity, entries;
static unsigned *slots;
extern int amx_GetAddr(void *, int, int **);
extern int amx_StrLen(const int *, int *);
extern int amx_GetString(char *, const int *);
extern int nx_movie_collection_run(unsigned slot);

static unsigned managed_slot(void *amx, int arg)
{
    const char *prefix = "pfs:/__contents/contents/video/";
    char uri[256];
    int length, *cells;
    if (amx_GetAddr(amx, arg, &cells) || amx_StrLen(cells, &length) ||
        length <= 0 || (unsigned)length >= sizeof(uri) || amx_GetString(uri, cells))
        return 0;
    if (strncmp(uri, prefix, strlen(prefix))) return 0;
    const char *name = strrchr(uri, '/');
    if (!name || strlen(name) != 17 || strncmp(name, "/nxv-", 5) || strcmp(name+13, ".psm"))
        return 0;
    unsigned slot = 0;
    for (unsigned i = 5; i < 13; i++) {
        unsigned c = (unsigned char)name[i];
        if (c < '0' || c > '9') return 0;
        slot = slot*10 + c-'0';
    }
    return slot;
}

static int movie_clear(void *amx, int *args)
{
    int rc = clear_list(amx, args);
    entries = 0;
    return rc;
}

static int movie_add(void *amx, int *args)
{
    int rc = add(amx, args);
    int query[1] = {0};
    int count = list_count(amx, query);
    if (count <= 0 || (unsigned)count <= entries) return rc;
    if ((unsigned)count > capacity) {
        if ((unsigned)count > SIZE_MAX/sizeof(*slots)) return rc;
        unsigned *next = realloc(slots, (size_t)count*sizeof(*slots));
        if (!next) return rc;
        slots = next;
        capacity = (unsigned)count;
    }
    while (entries < (unsigned)count) slots[entries++] = 0;
    slots[count-1] = managed_slot(amx, args[1]);
    return rc;
}

static int movie_play(void *amx, int *args)
{
    unsigned index = (unsigned)args[1];
    if (index < entries && slots[index])
        return nx_movie_collection_run(slots[index]);
    return play(amx, args);
}

void Init(void)
{
    stock = dlopen("/opt0/bn/modules/nexus-movie-stock.so", RTLD_NOW | RTLD_LOCAL);
    if (!stock) { fprintf(stderr,"Nexus Movie: %s\n",dlerror()); return; }
    const struct entry *table = dlsym(stock, "FuncTable");
    void (*init)(void) = dlsym(stock, "Init");
    void (*shutdown)(void) = dlsym(stock, "Exit");
    if (!table || !init || !shutdown || table[8].name) return;
    for (unsigned i = 0; i < 8; i++) {
        if (!table[i].name || !table[i].call) return;
        movie_natives[i] = table[i];
        if (!strcmp(table[i].name, "movieListClear")) {
            clear_list = table[i].call;
            movie_natives[i].call = movie_clear;
        } else if (!strcmp(table[i].name, "movieListAdd")) {
            add = table[i].call;
            movie_natives[i].call = movie_add;
        } else if (!strcmp(table[i].name, "movieListNum")) {
            list_count = table[i].call;
        } else if (!strcmp(table[i].name, "moviePlay")) {
            play = table[i].call;
            movie_natives[i].call = movie_play;
        }
    }
    init();
    stock_exit = shutdown;
}

void Exit(void)
{
    if (stock_exit) stock_exit();
    if (stock) dlclose(stock);
    free(slots);
    slots = NULL;
    entries = capacity = 0;
    stock = NULL;
    stock_exit = NULL;
}
