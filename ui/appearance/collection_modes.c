/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Exclusive native Collection/List presentation modes.
 * PSBBN owns both camera animation and the shared footer button bar.
 * LUNA's classic list/art geometry is a read-only visual reference.
 * Reference: LUNA nhddl/src/ui/view_classic.c, Danny Nunez (dnunezx), 2026.
 * The native dashboard remains responsible for selection, options and launch. */
#include <stdint.h>

enum {
    AMX_ALLOT = 0x78b1f0, AMX_RELEASE = 0x78b938, AMX_GET_ADDR = 0x78b530,
    RECV_MESSAGE = 0x509f70, PAD_STATE = 0x519330, SELF = 0x4c2920,
    SCENE = 0x4c2a30, CAMERA = 0x4c2af8, CREATE_NULL = 0x4c2cf8,
    GET_OBJECT = 0x4b5930, OBJECT_COLOR = 0x719d70,
    CREATE_PLAIN_LABEL = 0x4c3110,
    CREATE_HERMITE = 0x4c4160, VALID = 0x4c2cb8, HIDE = 0x4c5368,
    GET_POSITION = 0x4c6088, GET_COLOR = 0x4c7580,
    ANIM_MOVE = 0x4c9ae0, ANIM_COLOR = 0x4ca3c0, ANIM_STATE = 0x4cb028,
    GET_SYSTEM = 0x51b0a0, SET_SYSTEM = 0x51ae60,
    GET_SYSTEM_TEXT = 0x51c1d8, SET_SYSTEM_TEXT = 0x51b6e0,
    DISP_2D = 0x4c2bd8, CREATE_LABEL = 0x4c3260, DESTROY = 0x4c4f98,
    SET_POSITION = 0x4c5f38, SET_COLOR = 0x4c7440,
    CREATE_PLANE = 0x4c2f10, SET_SCALE = 0x4c7210, SET_ROT = 0x4c6358,
    SET_TEXTURE = 0x4c76f0,
    IMG_START = 0x4fe848, IMG_SYNC = 0x5008e0, IMG_TEX = 0x500ff8,
    IMG_KEEP = 0x5010a8, IMG_RELEASE = 0x5011b8, IMG_RESOURCE = 0x5012f0,
    SET_OPTION_INT = 0x4c7b30, SET_OPTION_TEXT = 0x4c81f0, FONT_ID = 0x4cb648,
    GET_PUBVAR = 0x51a3b0, SET_PUBVAR = 0x51a148, GET_TITLE_DATA = 0x4e56b8, SEND_MESSAGE = 0x509e20,
    GET_ARG = 0x51a660, AVAL_GET_VALUE = 0x4e9468, ATTACH_SCRIPT = 0x519908,
    FRAME_RATE = 0x51c9b0, IMPORT_START = 0x4d1ea8, IMPORT_STATUS = 0x4d1ee0,
    XML_LOAD_START = 0x527f38, XML_LOAD_SET_OPTION = 0x528fc0, FILE_LSTAT = 0x4fad00,
    SHOW = 0x4c51e8, HIDE_CHILDREN = 0x4c53d8, SHOW_CHILDREN = 0x4c52a8,
    CURSOR_MANAGER = 2048 / 4, CATEGORY_MENU = 2052 / 4, ALBUM_MENU = 2056 / 4,
    ALBUM_TYPE = 2588 / 4, ALBUM_COUNT = 2592 / 4, SELECT_NAME = 5752, CURSOR_NAME = 5224,
    TITLE_COLUMN = 4, RESOURCE_COLUMN = 16,
    UP = 0x10, RIGHT = 0x20, DOWN = 0x40, LEFT = 0x80,
    CONFIRM = 0x2000, CANCEL = 0x4000, SQUARE = 0x8000, OPTIONS = 0x1000,
    ROWS = 9, TITLE_CELLS = 256,
    COLLECTION = 0, WAIT_LIST, ENTER_LIST, LIST, EXIT_LIST, SUSPENDED, LEAVING_LIST,
    STOCK_ROOTS = 64, FADE_NODES = 256, CAROUSEL_FADE_TICKS = 15, LIST_FADE_TICKS = 20,
    ART_SLOTS = 3,
};

/* Native functions expect their original PIC entry address in t9. */
extern int guest_call(uint32_t entry, void *amx, uintptr_t a1, uintptr_t a2, uintptr_t a3);
extern unsigned collection_ticks(void);
volatile unsigned collection_debug[32];
volatile unsigned artwork_debug[32];
volatile unsigned list_layout_debug[32];
volatile int collection_path[256];
volatile unsigned collection_entry_debug[16];
volatile unsigned list_options_debug[32];

static struct { int owner, object, rgba[4], saved, visible, children; } stock[STOCK_ROOTS];
static struct { int *object; int handle; int rgba[4]; } fade_nodes[FADE_NODES];
static int fade_count;
static struct {
    void *script;
    int owner, category, focus, focus_gate, visible, children;
} early_entry;

static struct {
    void *script;
    int owner, category, album, focus;
    int list, enter_pending, sidebar_hidden, entry_handled, return_top_pending;
    int focus_visual, catalog_count, library_page, focus_visible, focus_children;
    unsigned buttons_down;
    int selected, count, window_start;
    int heading, hint, rows[ROWS], glow, cover, disc, missing, counter;
    int disc_tex, cover_tex, glow_tex, decoding, requested, artwork, disc_attempted, glow_attempted;
    int game_disc_tex, disc_artwork, cover_target, cover_fallback, shown_disc_tex;
    struct { int index, cover, disc, cover_done, disc_done, fallback, jacket_tried, square_jacket; } cache[ART_SLOTS];
    int cache_initialized, cache_album, cache_count, cache_direction, discard_decode;
    unsigned rotation_start;
    unsigned hidden_since;
    int rotation_paused, missing_kind;
    unsigned repeat_at;
    int root, phase, eligible, camera, target, camera_saved, footer_owned, footer_kind, footer_bit, footer_base, resume_pose;
    int camera_pos[3], target_pos[3], footer_original[64];
    unsigned transition_end, transition_start;
    int transition_step;
    int wait_camera[3], wait_target[3], wait_valid;
    unsigned wait_since;
} view;

static uint32_t word(const unsigned char *data)
{
    return data[0] | (uint32_t)data[1] << 8 |
           (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
}

static int find_script(void *amx, unsigned code, unsigned data)
{
    const unsigned char *base = (void *)(uintptr_t)word(amx);
    return word(base + 12) == code && word(base + 16) == data;
}

static int native(uint32_t entry, void *amx, const int *args)
{
    return guest_call(entry, amx, (uintptr_t)args, 0, 0);
}

static int self(void *amx)
{
    return native(SELF, amx, (int[]){0});
}

static int *address(void *amx, int offset)
{
    int *output = 0;
    guest_call(AMX_GET_ADDR, amx, offset, (uintptr_t)&output, 0);
    return output;
}

static int begin_scratch(void *amx, int cells, int *offset, int **memory)
{
    return guest_call(AMX_ALLOT, amx, cells, (uintptr_t)offset, (uintptr_t)memory) == 0;
}

static void end_scratch(void *amx, int offset)
{
    guest_call(AMX_RELEASE, amx, offset, 0, 0);
}

static int real(float value)
{
    union { float value; int bits; } cell = {value};
    return cell.bits;
}

static int option(const char key[4])
{
    /* Dashboard option and message IDs store the first character in the low byte. */
    return (uint32_t)key[0] | (uint32_t)key[1] << 8 |
           (uint32_t)key[2] << 16 | (uint32_t)key[3] << 24;
}

static void set_option(void *amx, int object, const char key[4], int value)
{
    native(SET_OPTION_INT, amx, (int[]){12, object, option(key), value});
}

static int valid(void *amx, int object)
{
    return object > 0 && native(VALID, amx, (int[]){4, object});
}

static void forget(int object)
{
    for (int i = 0; i < STOCK_ROOTS; ++i)
        if (stock[i].object == object)
            stock[i].object = 0;
}

static int presentation_root(void *amx)
{
    if (!view.root) {
        int parent = native(DISP_2D, amx, (int[]){4, 0});
        view.root = native(CREATE_NULL, amx, (int[]){4, parent});
        forget(view.root);
    }
    return view.root;
}

static int label(void *amx, float x, float y, int size)
{
    int root = presentation_root(amx);
    if (root <= 0)
        return 0;
    int object = native(CREATE_LABEL, amx, (int[]){4, root});
    if (object <= 0)
        return 0;
    forget(object);
    set_option(amx, object, "FONT", native(FONT_ID, amx, (int[]){4, 0}));
    set_option(amx, object, "HALN", 0);
    set_option(amx, object, "VALN", 1);
    set_option(amx, object, "FSIZ", size);
    set_option(amx, object, "ZSRT", 3);
    /* A null reference means parent-local coordinates, not world space. */
    native(SET_POSITION, amx, (int[]){20, object, real(x), real(y), 0, 0});
    native(SHOW, amx, (int[]){4, object});
    return object;
}

static void color(void *amx, int object, float r, float g, float b)
{
    native(SET_COLOR, amx, (int[]){20, object, real(r), real(g), real(b), real(1)});
}

static void position(void *amx, int object, float x, float y)
{
    native(SET_POSITION, amx, (int[]){20, object, real(x), real(y), 0, 0});
}

static int plane(void *amx, float x, float y, float width, float height, int z)
{
    int root = presentation_root(amx);
    int object = root > 0 ? native(CREATE_PLANE, amx, (int[]){4, root}) : 0;
    if (object <= 0)
        return 0;
    forget(object);
    position(amx, object, x, y);
    native(SET_SCALE, amx, (int[]){16, object, real(width), real(height), real(1)});
    set_option(amx, object, "ZSRT", z);
    native(SHOW, amx, (int[]){4, object});
    return object;
}

static void texture(void *amx, int object, int tex)
{
    native(SET_TEXTURE, amx, (int[]){16, object, tex, 0, -1});
}

static void literal(int *output, const char *text)
{
    while (*text)
        *output++ = (unsigned char)*text++;
    *output = 0;
}

static void unpack(int *buffer, unsigned capacity)
{
    /* datGetData returns packed AMX strings. Expand backwards before appending
     * an unpacked suffix or clipping text; a packed cell holds four bytes. */
    if ((unsigned)buffer[0] <= 255)
        return;
    unsigned length = 0;
    while (length + 1 < capacity) {
        unsigned shift = (3 - (length & 3)) * 8;
        if (!((unsigned)buffer[length / 4] >> shift & 255))
            break;
        ++length;
    }
    for (unsigned i = length; i; --i) {
        unsigned index = i - 1;
        buffer[index] = (unsigned)buffer[index / 4] >> ((3 - (index & 3)) * 8) & 255;
    }
    buffer[length] = 0;
}

/* This exact, pinned Game Collection initialization call reads GameAlbumMode.
 * Select its existing Disc mode only for the explicit Top Menu shortcut;
 * ordinary entry starts the library even after a previous Disc visit. */
int collection_album_mode(void *amx, const int *args)
{
    int result = native(AVAL_GET_VALUE, amx, args);
    if (args[0] != 16 || args[1] != 4720 || args[2] != 0 || args[4] != 4 ||
        !find_script(amx, 2788, 89048))
        return result;
    int offset, *buffer;
    if (!begin_scratch(amx, 64, &offset, &buffer))
        return result;
    literal(buffer, "nexus_disc");
    buffer[32] = 0;
    int found = native(GET_ARG, amx, (int[]){12, offset, offset + 128, 16});
    unpack(buffer + 32, 16);
    int disc = found && buffer[32] == '1' && buffer[33] == 0;
    end_scratch(amx, offset);
    int *destination = address(amx, args[3]);
    if (!destination)
        return result;
    destination[0] = disc ? '1' : '0';
    destination[1] = 0;
    collection_entry_debug[0] = (unsigned)(uintptr_t)amx;
    collection_entry_debug[1] = disc;
    ++collection_entry_debug[2];
    return 0;
}

static void text(void *amx, int object, int offset)
{
    if (object)
        native(SET_OPTION_TEXT, amx, (int[]){12, object, option("UTF8"), offset});
}

static void destroy(void *amx, int *object)
{
    if (*object)
        native(DESTROY, amx, (int[]){4, *object});
    *object = 0;
}

static void clear_rows(void *amx)
{
    destroy(amx, &view.heading);
    for (unsigned i = 0; i < ROWS; ++i)
        destroy(amx, &view.rows[i]);
    destroy(amx, &view.glow);
    destroy(amx, &view.cover);
    destroy(amx, &view.disc);
    destroy(amx, &view.missing);
    destroy(amx, &view.counter);
    /* Kept image handles belong to this native Script's ImgData. Reuse them
     * across view toggles and Options; its destroy callback releases them when
     * the scene ends. A replacement cover releases its previous kept handle. */
    view.missing_kind = 0;
    view.selected = -2;
    view.count = -1;
}

static int *number(int *output, unsigned value)
{
    unsigned divisor = 1;
    while (value / divisor >= 10)
        divisor *= 10;
    do {
        *output++ = '0' + value / divisor;
        value %= divisor;
        divisor /= 10;
    } while (divisor);
    return output;
}

static void clear_art_cache(void *amx);
static void sync_art_cache(void *amx, int count);
static int *object_pointer(int id);

static void show_rows(void *amx, int selected, int count, int offset, int *buffer)
{
    if (view.selected == selected && view.count == count)
        return;
    int previous = view.selected;
    int start = selected >= 0 ? selected / ROWS * ROWS : 0;
    int window_changed = view.count != count || previous < 0 || selected < 0 || start != view.window_start;
    if (view.count != count && view.count >= 0) {
        if (!count)
            clear_rows(amx);
        view.artwork = -2;
        view.disc_artwork = -2;
        sync_art_cache(amx, count);
    }
    view.selected = selected;
    view.count = count;
    view.window_start = start;
    if (!view.heading) {
        view.heading = label(amx, 56, 104, 20);
        if (view.heading) {
            literal(buffer, "List");
            color(amx, view.heading, 1, 1, 1);
            text(amx, view.heading, offset);
        }
    }
    if (count) {
        if (!view.counter) {
            view.counter = label(amx, 584, 390, 14);
            set_option(amx, view.counter, "HALN", 2);
        }
        int *end = number(buffer, selected >= 0 ? selected + 1 : 0);
        *end++ = '/';
        *number(end, count) = 0;
        text(amx, view.counter, offset);
    }
    /* The original label-bound focus controller owns selection presentation. */
    if (view.glow) {
        /* The row band and selected name change together, never between rows. */
        position(amx, view.glow, 220, 142 + (selected - start) * 25);
        if (view.glow_tex) {
            texture(amx, view.glow, view.glow_tex);
            color(amx, view.glow, 1, 1, 1);
        } else {
            native(SET_COLOR, amx, (int[]){20, view.glow, real(.10f), real(.30f), real(.56f), real(.45f)});
        }
    }
    for (int i = 0; i < ROWS; ++i) {
        int index = start + i;
        if (index >= count && (count || i)) {
            destroy(amx, &view.rows[i]);
            continue;
        }
        if (!view.rows[i])
            view.rows[i] = label(amx, 56, 142 + i * 25, 16);
        if (!view.rows[i])
            continue;
        if (!window_changed) {
            if (index == selected)
                color(amx, view.rows[i], 1.0f, 1.0f, 1.0f);
            else if (index == previous)
                color(amx, view.rows[i], 0.86f, 0.89f, 0.94f);
            continue;
        }
        buffer[0] = 0;
        if (count)
            native(GET_TITLE_DATA, amx, (int[]){16, index, TITLE_COLUMN, offset, TITLE_CELLS});
        else
            literal(buffer, "No games");
        unpack(buffer, TITLE_CELLS);
        int length = 0;
        while (length < TITLE_CELLS - 1 && buffer[length])
            ++length;
        if (length > 30) {
            int end = 27;
            while (end && (buffer[end] & 0xc0) == 0x80)
                --end;
            literal(buffer + end, "...");
        }
        if (count && index == selected)
            color(amx, view.rows[i], 1.0f, 1.0f, 1.0f);
        else
            color(amx, view.rows[i], 0.86f, 0.89f, 0.94f);
        text(amx, view.rows[i], offset);
    }
    list_layout_debug[0] = start;
    list_layout_debug[1] = count - start < ROWS ? count - start : ROWS;
    list_layout_debug[2] = count ? start + list_layout_debug[1] - 1 : 0;
    list_layout_debug[3] = selected >= 0 ? selected - start : 0;
    list_layout_debug[4] = count;
    for (int i = 0; i < ROWS; ++i) {
        list_layout_debug[8+i] = view.rows[i];
        list_layout_debug[17+i] = view.rows[i] ? (unsigned)(uintptr_t)object_pointer(view.rows[i]) : 0;
    }
}

#include "exfat_jackets.inc"

/* Three texture pairs belong to the native Script's ImgData. Keep only the
 * selected entry and nearby entries; the native destroy callback releases all
 * remaining keeps when this Script dies. */
static void clear_art_cache(void *amx)
{
    /* The stock decoder still owns an in-flight result. Discard it even if
     * the new catalog reuses the same row number. */
    if (view.decoding == 2 || view.decoding == 4 || view.decoding == 5 || view.decoding == 6)
        view.discard_decode = 1;
    destroy(amx, &view.cover);
    destroy(amx, &view.disc);
    view.cover_tex = view.game_disc_tex = view.shown_disc_tex = 0;
    view.artwork = view.disc_artwork = view.cover_target = -2;
    for (int i = 0; i < ART_SLOTS; ++i) {
        if (view.cache_initialized) {
            if (view.cache[i].cover)
                native(IMG_RELEASE, amx, (int[]){4, view.cache[i].cover});
            if (view.cache[i].disc)
                native(IMG_RELEASE, amx, (int[]){4, view.cache[i].disc});
        }
        view.cache[i].index = -1;
        view.cache[i].cover = view.cache[i].disc = 0;
        view.cache[i].cover_done = view.cache[i].disc_done = view.cache[i].fallback = 0;
        view.cache[i].jacket_tried = 0;
        view.cache[i].square_jacket = 0;
    }
    view.cache_initialized = 1;
    view.cache_album = view.album;
    view.cache_direction = 1;
}

static void sync_art_cache(void *amx, int count)
{
    if (!view.cache_initialized || view.cache_album != view.album || view.cache_count != count) {
        clear_art_cache(amx);
        view.cache_count = count;
    }
}

static int find_art(int index)
{
    for (int i = 0; i < ART_SLOTS; ++i)
        if (view.cache[i].index == index)
            return i;
    return -1;
}

static int retain_art_slot(void *amx, int index, int selected)
{
    int slot = find_art(index);
    if (slot >= 0)
        return slot;
    int farthest = -1;
    for (int i = 0; i < ART_SLOTS; ++i) {
        if (view.cache[i].index < 0) {
            slot = i;
            break;
        }
        if (view.cache[i].index == selected || (view.decoding && view.cache[i].index == view.requested))
            continue;
        int distance = view.cache[i].index - selected;
        if (distance < 0)
            distance = -distance;
        if (distance > farthest) {
            farthest = distance;
            slot = i;
        }
    }
    if (slot < 0)
        return -1;
    if (view.cache[slot].index >= 0)
        ++artwork_debug[6];
    if (view.cache[slot].cover)
        native(IMG_RELEASE, amx, (int[]){4, view.cache[slot].cover});
    if (view.cache[slot].disc)
        native(IMG_RELEASE, amx, (int[]){4, view.cache[slot].disc});
    view.cache[slot].index = index;
    view.cache[slot].cover = view.cache[slot].disc = 0;
    view.cache[slot].cover_done = view.cache[slot].disc_done = view.cache[slot].fallback = 0;
    view.cache[slot].jacket_tried = 0;
    view.cache[slot].square_jacket = 0;
    return slot;
}

static void start_cached_art(void *amx, int slot, int selected, int offset, int *buffer)
{
    int index = view.cache[slot].index;
    int cover = !view.cache[slot].cover_done;
    buffer[0] = 0;
    native(GET_TITLE_DATA, amx, (int[]){16, index, RESOURCE_COLUMN, offset, TITLE_CELLS - 16});
    unpack(buffer, TITLE_CELLS - 16);
    int length = 0;
    while (length < TITLE_CELLS - 16 && buffer[length])
        ++length;
    if (!length || length >= TITLE_CELLS - 16) {
        view.cache[slot].cover_done = view.cache[slot].disc_done = 1;
        return;
    }
    int jacket = 0;
    if (cover && !view.cache[slot].jacket_tried) {
        char resource[72], uri[80];
        view.cache[slot].jacket_tried = 1;
        if (jacket_cells(buffer, TITLE_CELLS - 16, resource) && jacket_uri(resource, 0, uri)) {
            jacket = 1;
            literal(buffer, uri);
        }
    }
    if (!jacket)
        literal(buffer + length, cover ? (view.cache[slot].fallback ? "/jkt_001.png" : "/opl_cov.png") : "/opl_ico.png");
    for (int i = 0; i < TITLE_CELLS; ++i)
        collection_path[i] = buffer[i];
    native(IMG_START, amx, (int[]){24, offset, 0, 0, -1, 100, 0});
    view.requested = index;
    view.decoding = jacket ? 6 : cover ? (view.cache[slot].fallback ? 5 : 2) : 4;
    ++artwork_debug[3];
    if (index != selected)
        ++artwork_debug[4];
}

/* Poll one native decoder without cancelling or joining in-flight work. */
static void poll_art(void *amx)
{
    if (view.decoding) {
        int status = native(IMG_SYNC, amx, (int[]){0});
        if (status != 0) {
            int tex = status == 1 && !view.discard_decode ? native(IMG_TEX, amx, (int[]){0}) : 0;
            if (view.discard_decode) {
                ++artwork_debug[5];
            } else if (view.decoding == 1) {
                view.disc_tex = tex;
                if (tex)
                    native(IMG_KEEP, amx, (int[]){4, tex});
            } else if (view.decoding == 3) {
                view.glow_tex = tex;
                if (tex)
                    native(IMG_KEEP, amx, (int[]){4, tex});
                if (tex && view.glow) {
                    texture(amx, view.glow, tex);
                    color(amx, view.glow, 1, 1, 1);
                }
            } else {
                int slot = find_art(view.requested);
                if (slot < 0) {
                    ++artwork_debug[5];
                } else if (view.decoding == 6 && !tex) {
                    /* Retry the regular front cover after a failed cached PNG. */
                    view.cache[slot].cover_done = 0;
                } else if (view.decoding == 2 && status != 1) {
                    view.cache[slot].fallback = 1;
                } else {
                    if (tex)
                        native(IMG_KEEP, amx, (int[]){4, tex});
                    if (view.decoding == 4) {
                        view.cache[slot].disc = tex;
                        view.cache[slot].disc_done = 1;
                    } else {
                        view.cache[slot].cover = tex;
                        view.cache[slot].cover_done = 1;
                        view.cache[slot].square_jacket = view.decoding == 6;
                    }
                }
            }
            view.decoding = 0;
            view.discard_decode = 0;
        }
    }
}

static void show_art(void *amx, int selected, int count, int offset, int *buffer)
{
    sync_art_cache(amx, count);
    if (selected < 0 || selected >= count)
        return;
    if (view.cover_target != selected) {
        int previous = view.cover_target;
        if (previous >= 0 && previous != selected)
            view.cache_direction = selected > previous ? 1 : -1;
        destroy(amx, &view.cover);
        destroy(amx, &view.disc);
        view.cover_tex = view.game_disc_tex = view.shown_disc_tex = 0;
        view.artwork = view.disc_artwork = -2;
        view.cover_target = selected;
        int hit = find_art(selected);
        if (hit >= 0 && view.cache[hit].cover_done && view.cache[hit].disc_done)
            ++artwork_debug[1];
        else
            ++artwork_debug[2];
        artwork_debug[0] = selected;
        artwork_debug[11] = collection_ticks();
        artwork_debug[12] = 0;
    }
    poll_art(amx);
    int slot = retain_art_slot(amx, selected, selected);
    if (slot >= 0 && !view.decoding && !view.cache[slot].cover_done)
        start_cached_art(amx, slot, selected, offset, buffer);
    if (!view.glow_tex && !view.decoding && !view.glow_attempted) {
        literal(buffer, "file:/opt0/bn/nexus/appearance/list-glow.tm2");
        native(IMG_START, amx, (int[]){24, offset, 0, 0, -1, 100, 0});
        view.decoding = 3;
        view.glow_attempted = 1;
    }
    if (!view.disc_tex && !view.decoding && !view.disc_attempted) {
        literal(buffer, "file:/opt0/bn/nexus/appearance/list-disc.tm2");
        native(IMG_START, amx, (int[]){24, offset, 0, 0, -1, 100, 0});
        view.decoding = 1;
        view.disc_attempted = 1;
    }
    if (slot >= 0 && !view.decoding) {
        if (!view.cache[slot].cover_done || !view.cache[slot].disc_done) {
            start_cached_art(amx, slot, selected, offset, buffer);
        } else {
            int direction = view.cache_direction ? view.cache_direction : 1;
            int candidates[] = {selected + direction, selected - direction,
                                selected + 2*direction, selected - 2*direction};
            int considered = 0;
            for (unsigned i = 0; i < sizeof(candidates)/sizeof(candidates[0]) && considered < ART_SLOTS-1; ++i) {
                int index = candidates[i];
                if (index < 0 || index >= count)
                    continue;
                ++considered;
                int neighbour = retain_art_slot(amx, index, selected);
                if (neighbour >= 0 && (!view.cache[neighbour].cover_done || !view.cache[neighbour].disc_done)) {
                    start_cached_art(amx, neighbour, selected, offset, buffer);
                    break;
                }
            }
        }
    }
    slot = find_art(selected);
    if (slot >= 0 && view.cache[slot].cover_done) {
        view.cover_tex = view.cache[slot].cover;
        view.artwork = selected;
    }
    if (slot >= 0 && view.cache[slot].disc_done) {
        view.game_disc_tex = view.cache[slot].disc;
        view.disc_artwork = selected;
        if (view.cache[slot].cover_done && !artwork_debug[12])
            artwork_debug[12] = collection_ticks();
    }
    artwork_debug[7] = 0;
    artwork_debug[16] = 0;
    for (int i = 0; i < ART_SLOTS; ++i) {
        artwork_debug[13+i] = view.cache[i].index + 1;
        artwork_debug[7] += (view.cache[i].cover != 0) + (view.cache[i].disc != 0);
        if (view.cache[i].index >= 0 && view.cache[i].cover_done && view.cache[i].disc_done)
            artwork_debug[16] |= 1u << i;
    }
    artwork_debug[8] = view.decoding;
    artwork_debug[9] = view.requested;
    if (view.cover_tex && view.artwork == selected && !view.cover) {
        view.cover = plane(amx, 500, 202, 140, slot >= 0 && view.cache[slot].square_jacket ? 140 : 196, 4);
        if (view.cover)
            texture(amx, view.cover, view.cover_tex);
    }
    int ready = view.cover_tex && view.artwork == selected;
    if (view.cover)
        native(ready ? SHOW : HIDE, amx, (int[]){4, view.cover});
    if (!ready) {
        if (!view.missing)
            view.missing = label(amx, 443, 202, 14);
        int kind = view.artwork == selected ? 2 : 1;
        if (view.missing && kind != view.missing_kind) {
            literal(buffer, kind == 2 ? "Cover unavailable" : "Loading cover...");
            text(amx, view.missing, offset);
            view.missing_kind = kind;
        }
    } else {
        destroy(amx, &view.missing);
        view.missing_kind = 0;
    }
    int disc_tex = view.disc_artwork == selected && view.game_disc_tex ? view.game_disc_tex : view.disc_tex;
    if (disc_tex && !view.disc) {
        view.disc = plane(amx, 500, 358, 96, 96, 4);
        view.shown_disc_tex = 0;
    }
    if (view.disc && disc_tex != view.shown_disc_tex) {
        texture(amx, view.disc, disc_tex);
        view.shown_disc_tex = disc_tex;
    }
    unsigned phase = (collection_ticks() - view.rotation_start) % 3000;
    collection_debug[21] = phase;
    collection_debug[22] = disc_tex;
    collection_debug[23] = view.cover_tex;
    collection_debug[24] = view.artwork;
    collection_debug[25] = view.requested == selected || view.decoding == 1 || view.decoding == 3 ? view.decoding : 0;
    if (view.disc)
        native(SET_ROT, amx, (int[]){24, view.disc, 0, 0, real(phase * (6.283185307f / 3000)), 0, 0});
}

#include "native_mode_controller.inc"
