/* SPDX-License-Identifier: MIT. Cached title browser for the native NetLink ELF. */
#include "browser.h"
#include "activity.h"
#include "baseline.h"
#include "glyphs.h"
#include <stdio.h>
#include "favorites.h"
#include <string.h>
#include <zlib.h>

typedef struct { unsigned offset, bytes; int w, h; } Surface;
typedef struct { int row, card, first, count, initial, activity_row, preferred, list_row; unsigned key; } Game;
typedef struct { int page, servers, guide; const char *serial; int supported, first_link, links; } Edition;
#include "boards.h"

enum { VISIBLE = 7, WIDTH = 640, HEIGHT = 448 };
typedef enum { HOME, LIST, DETAIL, GUIDE, LINK, DISC, MENU, STATUS } Screen;
static Screen screen = HOME;
static int home_row, title, edition, server, status_page = STATUS_START;
static int link_page;
static int disc_message, disc_requested;
typedef enum { ALL_GAMES, FAVORITES, ACTIVITY } View;
static View view, return_view;
static int remembered[3]={0,-1,-1};
static int order[GAME_COUNT], position, length;
static int dirty=1, loaded, session_only;
static PlayerReport latest;

void browser_report(const PlayerReport *report)
{
    if (strcmp(report->time,latest.time[0] ? latest.time : FRONTIERS_BASELINE)<0) return;
    if (report->players==latest.players && !strcmp(report->time,latest.time)) return;
    latest=*report;
    dirty=1;
}
static unsigned char favorites[GAME_COUNT], pending[GAME_COUNT];
extern const unsigned char boards_z[];
static unsigned int scratch[306*280] __attribute__((aligned(64)));

static void read_favorites(void)
{
    if (loaded) return;
    Favorites stored;
    if (favorites_load(&stored))
        for (int i=0;i<GAME_COUNT;++i)
            if (!pending[i]) favorites[i]=favorites_contains(&stored,games[i].key);
    loaded=1;
}

static void select_position(int pos)
{
    if (!length) return;
    position=pos<0 ? 0 : pos>=length ? length-1 : pos;
    title=order[position];
    remembered[view]=title;
}

static void rebuild(View target)
{
    read_favorites();
    int wanted=remembered[target], nearest=0;
    view=target;
    length=0;
    int count=view==ACTIVITY ? ACTIVITY_COUNT : GAME_COUNT;
    for (int i=0;i<count;++i) {
        int id=view==ACTIVITY ? activity_order[i] : i;
        if (view==FAVORITES && !favorites[id]) continue;
        if (id==wanted || (view==FAVORITES && id<wanted)) nearest=length;
        order[length++]=id;
    }
    select_position(nearest);
}

static void shortcut(View target)
{
    if (target==FAVORITES) loaded=0;
    if (view==target) {
        rebuild(return_view);
        return_view=ALL_GAMES;
    } else {
        return_view=view;
        rebuild(target);
    }
}

static void toggle_favorite(void)
{
    favorites[title]=!favorites[title];
    pending[title]=1;
    FavoriteChange changes[GAME_COUNT];
    unsigned count=0;
    for (int i=0;i<GAME_COUNT;++i)
        if (pending[i]) {
            changes[count].key=games[i].key;
            changes[count++].add=favorites[i];
        }
    Favorites saved;
    session_only=!favorites_save(changes,count,&saved);
    if (!session_only) {
        memset(pending,0,sizeof(pending));
        for (int i=0;i<GAME_COUNT;++i)
            favorites[i]=favorites_contains(&saved,games[i].key);
    }
    rebuild(view);
}

static void jump_letter(int direction)
{
    if (view==ACTIVITY) return;
    int p=position;
    do {
        p+=direction;
        if (p<0 || p>=length) return;
    } while (games[order[p]].initial==games[title].initial);
    if (direction<0)
        while (p>0 && games[order[p-1]].initial==games[order[p]].initial) --p;
    select_position(p);
}

static const Edition *current_edition(void) { return &editions[games[title].first + edition]; }

int browser_input(Action key)
{
    dirty = 1;
    switch (screen) {
    case HOME:
        if (key == BACK) return 0;
        if (key == UP || key == DOWN) home_row = key == DOWN;
        if (key==OPEN) {
            screen=home_row ? STATUS : LIST;
            status_page=STATUS_START;
            if (screen==LIST) rebuild(ALL_GAMES);
        }
        break;
    case LIST:
        if (key==SOURCES) shortcut(FAVORITES);
        else if (key==SHOW_ACTIVITY) shortcut(ACTIVITY);
        else if (key==BACK || (!length && key==OPEN)) {
            if (view==ALL_GAMES) screen=HOME;
            else shortcut(view);
        } else if (length) {
            if (key==OPEN) {
                screen=DETAIL;
                edition=view==FAVORITES ? 0 : games[title].preferred;
                server=0;
            } else if (key==OPTIONS) screen=MENU;
            else if (key==UP || key==DOWN) select_position(position+(key==DOWN ? 1 : -1));
            else if (key==NEXT_PAGE || key==PREV_PAGE)
                select_position(position+(key==NEXT_PAGE ? VISIBLE : -VISIBLE));
            else if (key==NEXT_LETTER || key==PREV_LETTER) jump_letter(key==NEXT_LETTER ? 1 : -1);
        }
        break;
    case MENU:
        if (key==BACK) screen=LIST;
        else if (key==OPEN) { toggle_favorite(); screen=LIST; }
        break;
    case DETAIL:
        if (key == BACK) screen = LIST;
        else if (key == OPEN && current_edition()->guide >= 0) screen = GUIDE;
        else if (key == UP && server > 0) --server;
        else if (key == DOWN && server + 1 < current_edition()->servers) ++server;
        else if (key == NEXT_PAGE || key == PREV_PAGE) {
            int count = games[title].count;
            edition = (edition + (key == NEXT_PAGE ? 1 : count-1)) % count;
            server = 0;
        }
        break;
    case GUIDE:
        if (key == BACK) screen = DETAIL;
        else if (key == SOURCES) { screen = LINK; link_page = 0; }
        else if (key == PLAY_DISC && current_edition()->supported) {
            screen = DISC;
            disc_message = DISC_PROMPT;
        }
        break;
    case LINK:
        if (key == BACK) screen = GUIDE;
        else if (key == NEXT_LETTER || key == PREV_LETTER) {
            int count = current_edition()->links;
            link_page = (link_page + (key == NEXT_LETTER ? 1 : count-1)) % count;
        }
        break;
    case DISC:
        if (key == BACK) screen = GUIDE;
        else if (key == OPEN) disc_requested = 1;
        break;
    case STATUS:
        if (key == BACK) screen = HOME;
        else if (key == UP && status_page > STATUS_START) --status_page;
        else if (key == DOWN && status_page+1 < SURFACE_COUNT) ++status_page;
        break;
    }
    return 1;
}

const char *browser_disc_request(void)
{
    if (!disc_requested) return NULL;
    disc_requested = 0;
    return current_edition()->serial;
}

void browser_disc_error(DiscError error)
{
    disc_message = error == DISC_ABSENT ? DISC_MISSING :
        error == DISC_DIFFERENT ? DISC_MISMATCH : DISC_INVALID;
    dirty = 1;
}

int browser_home(void) { return screen == HOME; }

static int blit(unsigned int *pixels, int id, int x, int y)
{
    const Surface *s = &surfaces[id];
    int full = s->w == WIDTH && s->h == HEIGHT;
    unsigned long bytes = (unsigned long)s->w*s->h*sizeof(*pixels);
    if (x < 0 || y < 0 || x+s->w > WIDTH || y+s->h > HEIGHT ||
        (!full && bytes > sizeof(scratch))) return 0;
    unsigned int *dst = full ? pixels : scratch;
    if (uncompress((Bytef *)dst, &bytes, boards_z+s->offset, s->bytes) != Z_OK ||
        bytes != (unsigned long)s->w*s->h*sizeof(*pixels)) return 0;
    if (!full)
        for (int row = 0; row < s->h; ++row)
            memcpy(pixels+(row+y)*WIDTH+x, dst+row*s->w, s->w*sizeof(*dst));
    return 1;
}

static void marker(unsigned int *pixels, int x, int y, int h)
{
    for (int row = 0; row < h; ++row)
        for (int col = 0; col < 4; ++col)
            pixels[(y+row)*WIDTH+x+col] = 0x80dce67c;
}

/* Returning zero avoids texture uploads between input events. */
static void report_box(unsigned *pixels,int x,int y,int w,int h,unsigned background,int detail)
{
    char pop[64],date[32];
    snprintf(pop,sizeof(pop),"%d player%s%s",latest.players,latest.players==1 ? "" : "s",
             detail ? "   /   Shared world population" : "");
    snprintf(date,sizeof(date),"%.*s  %.5s UTC",detail ? 10 : 5,latest.time+(detail ? 0 : 5),latest.time+11);
    for (int row=0;row<h;++row)
        for (int col=0;col<w;++col) pixels[(y+row)*WIDTH+x+col]=background;
    for (int i=0;i<2;++i) {
        int left=x;
        const char *s=i ? date : pop;
        unsigned color=i ? 0x80e1cdbe : latest.players ? 0x80dce67c : 0x80f9f5f3;
        for (;*s;++s) {
            const unsigned *glyph=glyphs[(unsigned char)*s-32];
            for (int gy=0;gy<20;++gy)
                for (int gx=0;gx<18;++gx)
                    if (glyph[gy+1]&(1u<<gx))
                        pixels[(y+gy+i*(h/2))*WIDTH+left+gx]=color;
            left+=(int)glyph[0];
        }
    }
}

int browser_draw(unsigned int *pixels)
{
    if (!dirty) return 0;
    dirty = 0;
    int ok;
    if (screen == LIST && view == ALL_GAMES && length) {
        int first=position-position%VISIBLE;
        if (first+VISIBLE>length) first=length>VISIBLE ? length-VISIBLE : 0;
        ok=blit(pixels,BROWSE_ALL,0,0);
        for (int n=0;n<VISIBLE && first+n<length;++n) {
            ok=ok && blit(pixels,games[order[first+n]].list_row,32,60+45*n);
            if (order[first+n]==FRONTIERS_GAME && latest.time[0])
                report_box(pixels,451,60+45*n,155,42,0x80452a1a,0);
        }
        int y=60+45*(position-first);
        marker(pixels,32,y,42);
        for (int x=32;x<608;++x) {
            pixels[(y-1)*WIDTH+x]=0x80dce67c;
            pixels[(y+42)*WIDTH+x]=0x80dce67c;
        }
        if (session_only) ok=ok && blit(pixels,SESSION_NOTICE,178,28);
    } else if (screen == LIST && length) {
        int background=view==FAVORITES ? BROWSE_FAVORITES : BROWSE_ACTIVITY;
        ok=blit(pixels,background,0,0);
        int row=position%VISIBLE, first=position-row;
        for (int n=0;n<VISIBLE && first+n<length;++n) {
            const Game *g=&games[order[first+n]];
            ok=ok && blit(pixels,view==ACTIVITY ? g->activity_row : g->row,32,119+34*n);
        }
        ok=ok && blit(pixels,games[title].card,310,94);
        if (view==FAVORITES && title==FRONTIERS_GAME && latest.time[0])
            report_box(pixels,324,94+FRONTIERS_CARD_Y,281,44,0x80452a1a,0);
        if (session_only && view!=ACTIVITY) ok=ok && blit(pixels,SESSION_NOTICE,32,90);
        marker(pixels,32,119+34*row,33);
    } else if (screen == DETAIL) {
        const Edition *e = current_edition();
        ok = blit(pixels,e->page + server/5,0,0);
        if (!strcmp(e->serial,"SLUS_207.44") && latest.time[0])
            report_box(pixels,32,126,570,56,0x80321a10,1);
        if (e->servers) marker(pixels,32,217+29*(server%5),21);
    } else if (screen == MENU) {
        ok = blit(pixels,OPTIONS_0 + favorites[title],0,0);
        marker(pixels,32,151,28);
    } else {
        int id = home_row;
        if (screen == GUIDE) id = current_edition()->guide + server;
        else if (screen == LINK) id = current_edition()->first_link + link_page;
        else if (screen == DISC) id = disc_message;
        else if (screen == STATUS) id = status_page;
        else if (screen == LIST) id = view==FAVORITES ? EMPTY_FAVORITES : EMPTY_ACTIVITY;
        ok = blit(pixels,id,0,0);
    }
    return ok ? 1 : -1;
}
