/* Pan the one visible custom bitmap inside its existing screen rectangle. */
#define paired_receive paired_receive_theme
#include "paired_wallpapers_v5.c"
#undef paired_receive
#ifndef PAIRED_LIST_OPTIONS
#define PAIRED_LIST_OPTIONS PAIR_LIST_OPTIONS_STATE
#endif

static struct {
    int main_scene, channel_scene, game_scene, owner, plane, crop;
    int channel_sampled;
    float previous_x, channel_pan;
} pan;

static int script_is(void *amx, unsigned code, unsigned data) {
    const unsigned char *program = (const void *)(uintptr_t)word(amx);
    return word(program + 12) == code && word(program + 16) == data;
}

static float cell_float(int cell) {
    union { int cell; float value; } number = {.cell = cell};
    return number.value;
}

static float limit(float value, float low, float high) {
    if (!(value >= low)) return low;
    return value > high ? high : value;
}

static int pan_pixels(float offset) {
    return (int)(limit(offset, -16, 16) + (offset < 0 ? -0.5f : 0.5f));
}

static void make_crop(int *cells, int offset) {
    /* The plane keeps drawing at 640 × 320. A centered 640 × 320
     * subrectangle of a virtual 672 × 336 image leaves 16 units per side. */
    cells[0] = bits((16.0f - offset) / 672.0f);
    cells[1] = bits(8.0f / 336.0f);
    cells[2] = bits(640.0f / 672.0f);
    cells[3] = bits(320.0f / 336.0f);
}

static float channel_offset(float x) {
    if (pan.channel_sampled) {
        float step = limit(x - pan.previous_x, -120, 120);
        pan.channel_pan = limit(pan.channel_pan * 0.90f - step * 0.12f, -16, 16);
    }
    pan.previous_x = x;
    pan.channel_sampled = 1;
    return pan.channel_pan;
}

static int visible_plane(void *amx) {
    for (unsigned i = 0; i < sizeof(layers)/sizeof(layers[0]); ++i)
        if (layers[i].handle && layers[i].role == 0 &&
            call_native(PAIR_VALID, amx, (int[]){4, layers[i].handle}))
            return layers[i].handle;
    return 0;
}

static void update_pan(void *amx, int scene) {
    int plane = visible_plane(amx);
    if (!plane) return;
    if (pan.main_scene != scene) {
        pan.main_scene = scene;
        pan.channel_sampled = 0;
        pan.channel_pan = 0;
    }
    if (pan.owner != layer_owner || pan.plane != plane) {
        pan.owner = layer_owner;
        pan.plane = plane;
        pan.crop = 17;
    }

    int in_channels = scene && scene == pan.channel_scene;
    int in_collection = scene && scene == pan.game_scene;
    if (!in_channels && !in_collection && !pan.crop) return;
    int offset, *cells;
    if (wp_call(PAIR_AMX_ALLOT, amx, 4, (uintptr_t)&offset, (uintptr_t)&cells)) return;
    float displacement = 0;
    if (in_channels || in_collection) {
        const volatile unsigned *slide = (const void *)(uintptr_t)PAIRED_LIST_OPTIONS;
        if (in_collection && slide[0]) {
            displacement = -16 * limit((500 - cell_float(slide[17])) / 340.0f, 0, 1);
        } else {
            int camera = call_native(PAIR_CAMERA, amx, (int[]){4, scene});
            if (camera > 0) {
                for (unsigned i = 0; i < 3; ++i) cells[i] = 0;
                if (in_channels) {
                    /* An offset point measures horizontal travel and turning. */
                    call_native(PAIR_GET_OFF_POS, amx,
                        (int[]){32, camera, offset, offset+4, offset+8, 0, 0, bits(360), 0});
                    displacement = channel_offset(cell_float(cells[0]));
                } else {
                    call_native(PAIR_GET_POS, amx, (int[]){20, camera, offset, offset+4, offset+8, 0});
                    displacement = -16 * limit(cell_float(cells[0]) / 300.0f, -1, 1);
                }
            }
        }
    }
    int pixels = pan_pixels(displacement);
    if (pixels != pan.crop) {
        make_crop(cells, pixels);
        if (call_native(PAIR_SET_OPTION_P, amx, (int[]){16, plane, 0x504f5243, offset, 4}))
            pan.crop = pixels;
    }
    wp_call(PAIR_AMX_RELEASE, amx, offset, 0, 0);
}

int paired_receive(void *amx, const int *args) {
    int result = paired_receive_theme(amx, args);
    if (args[0] != 20 || read_preference() == 1) return result;
    int bg = custom_background(amx);
    int top = !bg && script_is(amx, 1372, 17600);
    int game = !bg && !top && script_is(amx, 2788, 89048);
    if (!bg && !top && !game) return result;
    int main = call_native(PAIR_WND_SCENE, amx, (int[]){4, 1});
    if (!bg && (!main || main != call_native(PAIR_SCENE, amx, (int[]){4, 0}))) return result;
    if (game) pan.game_scene = main;
    if (!result) {
        /* CommonBG drains its queue once per script loop. Sample the settled
         * camera transform from the most recent animation pass. */
        if (bg) update_pan(amx, main);
        return result;
    }

    const unsigned *tag = amx_cells(amx, args[1]);
    if (!tag) return result;
    if (top) {
        if (*tag == 0x54455352 && pan.channel_scene == main) pan.channel_scene = 0; /* RSET */
        if (*tag == 0x4b4f4f4c || *tag == 0x4f544e49 || *tag == 0x4b434142) { /* LOOK/INTO/BACK */
            if (pan.channel_scene != main) pan.channel_sampled = 0;
            pan.channel_scene = main;
        }
    } else if (bg && main) {
        int *a = (int *)amx_cells(amx, args[2]);
        int *b = (int *)amx_cells(amx, args[3]);
        const unsigned *c = amx_cells(amx, args[4]);
        if (*tag == 0x4b4e494c && b && c && *b == bits(2) && !*c) /* Collection LINK */
            pan.game_scene = main;
        if (main == pan.game_scene && a && b && c && !*a) {
            if (*tag == 0x524f4f50 && *b == bits(600) && !*c) *a = bits(0.65f); /* POOR */
            if (*tag == 0x45444146 && !*b && *c == (unsigned)bits(600)) *a = bits(0.65f); /* FADE */
        }
    }
    return result;
}
