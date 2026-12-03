/* SPDX-License-Identifier: MIT. Standalone PS2 NetLink preview. */
#include <dmaKit.h>
#include <gsKit.h>
#include <kernel.h>
#include <iopcontrol.h>
#include <libpad.h>
#include <loadfile.h>
#include <math.h>
#include <sifrpc.h>
#include "browser.h"
#include "activity.h"
#include <string.h>

extern u32 ring_rgba[];
static u32 board_pixels[640 * 448] __attribute__((aligned(128)));
static unsigned char pad_buffer[256] __attribute__((aligned(64)));
static GSGLOBAL *gs;
static GSTEXTURE board, ring;

static void texture(GSTEXTURE *t, int w, int h, u32 *pixels)
{
    t->Width = w;
    t->Height = h;
    t->PSM = GS_PSM_CT32;
    t->Filter = GS_FILTER_LINEAR;
    t->Mem = pixels;
    t->Vram = gsKit_vram_alloc(gs, gsKit_texture_size(w, h, t->PSM), GSKIT_ALLOC_USERBUFFER);
}

/* Nexus's five-plane motion parameters from netlink_hub.c at cb37452.
 * Project the local Y flip before applying the parent pivot's Z rotation. */
static const struct {
    float start_x, start_y, size, opacity, half_spin, delay, direction;
} layers[] = {
    {0,0,350,.66f,35,44,1}, {0,576,280,.74f,30,33,-1},
    {-960,0,218,.82f,20,22,1}, {480,0,154,.89f,15,11,-1},
    {0,-544,96,.96f,25,0,1}
};

static void draw_rings(float t)
{
    const float pi = 3.14159265f;
    const float entry = fminf(t * .5f, 1);
    for (unsigned i = 0; i < 5; ++i) {
        float spin = layers[i].direction * pi * t / layers[i].half_spin;
        float flip = fmodf(fmaxf(t - layers[i].delay, 0), 55);
        float width = layers[i].size * cosf(pi * fminf(flip, 11) / 5.5f);
        float cx = 460 + layers[i].start_x * (1-entry);
        float cy = 233 + layers[i].start_y * (1-entry);
        float x[4], y[4];
        for (int k = 0; k < 4; ++k) {
            float dx = (k & 1 ? .5f : -.5f) * width;
            float dy = (k & 2 ? .5f : -.5f) * layers[i].size;
            x[k] = cx + dx*cosf(spin) - dy*sinf(spin);
            y[k] = (cy + dx*sinf(spin) + dy*cosf(spin)) * gs->Height / 480.f;
        }
        u64 color = GS_SETREG_RGBAQ(128,128,128,(int)(128*entry*layers[i].opacity),0);
        gsKit_prim_triangle_texture(gs,&ring,x[0],y[0],0,0,x[1],y[1],256,0,x[2],y[2],0,256,1,color);
        gsKit_prim_triangle_texture(gs,&ring,x[1],y[1],256,0,x[2],y[2],0,256,x[3],y[3],256,256,1,color);
    }
}

int main(int argc,char **argv)
{
    SifInitRpc(0);
    while (!SifIopReset("", 0)) {}
    while (!SifIopSync()) {}
    SifInitRpc(0);
    if (SifLoadModule("rom0:SIO2MAN",0,NULL)<0 || SifLoadModule("rom0:PADMAN",0,NULL)<0) return 1;
    padInit(0);
    if (!padPortOpen(0,0,pad_buffer)) return 1;
    gs = gsKit_init_global();
    gs->ZBuffering = GS_SETTING_OFF;
    gs->PSM = GS_PSM_CT32;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    dmaKit_init(D_CTRL_RELE_OFF,D_CTRL_MFD_OFF,D_CTRL_STS_UNSPEC,D_CTRL_STD_OFF,D_CTRL_RCYC_8,1<<DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);
    texture(&ring,256,256,ring_rgba);
    texture(&board,640,448,board_pixels);
    if (ring.Vram == GSKIT_ALLOC_ERROR || board.Vram == GSKIT_ALLOC_ERROR) return 1;
    gsKit_texture_upload(gs,&ring);
    const char *endpoint=NULL;
    for (int i=0;i<argc;++i)
        if (!strncmp(argv[i],"netlink=",8)) endpoint=argv[i]+8;
    activity_start(endpoint);
    int last = 0, held_frames = 0;
    const int hz = gs->Mode == GS_MODE_PAL ? 50 : 60;
    unsigned frame = 0;
    for (;;) {
        struct padButtonStatus pad;
        int state = padGetState(0,0);
        if ((state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) && padRead(0,0,&pad)) {
            int down = (~pad.btns) & 0xffff;
            int press = down & ~last;
            int direction = down & (PAD_UP | PAD_DOWN);
            if (direction && direction == (last & (PAD_UP | PAD_DOWN))) {
                ++held_frames;
                if (held_frames >= hz/2 && held_frames % (hz/6) == 0) press |= direction;
            } else held_frames = 0;
            last = down;
            static const struct { int button; Action action; } keys[] = {
                {PAD_CIRCLE,BACK}, {PAD_SELECT,SHOW_ACTIVITY}, {PAD_START,PLAY_DISC}, {PAD_SQUARE,SOURCES}, {PAD_CROSS,OPEN}, {PAD_TRIANGLE,OPTIONS}, {PAD_UP,UP},
                {PAD_DOWN,DOWN}, {PAD_L1,PREV_PAGE}, {PAD_R1,NEXT_PAGE},
                {PAD_LEFT,PREV_LETTER}, {PAD_RIGHT,NEXT_LETTER}
            };
            int stay = 1;
            for (unsigned i = 0; i < sizeof(keys)/sizeof(keys[0]); ++i)
                if (press & keys[i].button) { stay = browser_input(keys[i].action); break; }
            if (!stay) break;
        } else { last = 0; held_frames = 0; }
        const char *requested = browser_disc_request();
        if (requested) browser_disc_error(play_disc(requested));
        PlayerReport report;
        if (activity_poll(&report)) browser_report(&report);
        int update = browser_draw(board_pixels);
        if (update < 0) return 1;
        if (update) gsKit_texture_upload(gs, &board);
        gsKit_clear(gs,GS_SETREG_RGBAQ(6,13,36,128,0));
        /* Straight RGBA: (source - destination) * source alpha + destination. */
        gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
        if (browser_home()) draw_rings(frame / (gs->Mode == GS_MODE_PAL ? 50.f : 60.f));
        gsKit_prim_sprite_striped_texture(gs,&board,0,0,0,0,gs->Width,gs->Height,640,448,2,GS_SETREG_RGBAQ(128,128,128,128,0));
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
        /* gsKit polls the GS CSR. Yield so the SDK network service threads
         * can process DMA, DHCP and socket completions between frames. */
        activity_yield();
        ++frame;
    }
    padPortClose(0,0);
    padEnd();
    return 0;
}
