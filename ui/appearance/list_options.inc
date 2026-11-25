/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* List-owned presentation; original signed menu/action scripts own operations. */
enum { OPT_CLOSED, OPT_ENTER, OPT_OPEN, OPT_EXIT, OPT_NATIVE, OPT_TICKS = 28 };
enum { STOCK_OPTION_COUNT = 3, SETTINGS_OPTION = STOCK_OPTION_COUNT };
static struct {
    int phase, cursor, selected, album, count, key, available;
    int heading, name, items[STOCK_OPTION_COUNT+1], glow, notice, has_settings;
    int title[TITLE_CELLS], url[TITLE_CELLS];
    int latch, trigger, bridge, popup, menu, menu_choice, sent, dialog, footer;
    unsigned started, buttons, repeat;
    int camera[3], target[3];
} options;

static int settings_open(void *amx, unsigned held, int carousel, int offset, int *buffer);
static void settings_carousel_attach(void *amx, const int *args);

static void options_reset(void)
{
    volatile unsigned char *p = (volatile unsigned char *)&options;
    for (unsigned i = 0; i < sizeof(options); ++i)
        p[i] = 0;
    for (unsigned i = 0; i < 32; ++i)
        list_options_debug[i] = 0;
}

static int options_same(const int *a, const int *b)
{
    for (int i = 0; i < TITLE_CELLS; ++i) {
        if (a[i] != b[i]) return 0;
        if (!a[i]) return 1;
    }
    return 0;
}

static int options_read(void *amx, int selected, int field, int offset, int *buffer)
{
    buffer[0] = 0;
    native(GET_TITLE_DATA, amx, (int[]){16, selected, field, offset, TITLE_CELLS});
    unpack(buffer, TITLE_CELLS);
    return buffer[0] != 0;
}

static int options_identity(int offset, int *buffer)
{
    if (!valid(view.script, options.album) || view.album != options.album || view.catalog_count != options.count ||
        native(GET_PUBVAR, view.script, (int[]){8, view.album, SELECT_NAME}) != options.selected)
        return 0;
    buffer[0] = -1;
    native(GET_TITLE_DATA, view.script, (int[]){16, options.selected, 0, offset, 1});
    if (buffer[0] != options.key)
        return 0;
    options_read(view.script, options.selected, TITLE_COLUMN, offset, buffer);
    if (!options_same(buffer, options.title)) return 0;
    options_read(view.script, options.selected, 15, offset, buffer);
    return options_same(buffer, options.url);
}

static void options_objects(void *amx, int show)
{
    int ids[] = {options.heading, options.name, options.glow, options.notice,
                 options.items[0], options.items[1], options.items[2],
                 show && !options.has_settings ? 0 : options.items[SETTINGS_OPTION]};
    for (unsigned i = 0; i < sizeof(ids)/sizeof(ids[0]); ++i)
        if (ids[i]) native(show ? SHOW : HIDE, amx, (int[]){4, ids[i]});
}

static void options_geometry(void *amx, float t)
{
    float rows = -680*t, art = -340*t, menu = 680*(1-t);
    if (view.heading) position(amx, view.heading, 56+rows, 104);
    for (int i = 0; i < ROWS; ++i)
        if (view.rows[i]) position(amx, view.rows[i], 56+rows, 142+i*25);
    if (view.glow) position(amx, view.glow, 220+rows, 142+(view.selected-view.window_start)*25);
    if (view.counter) position(amx, view.counter, 584+rows, 390);
    if (view.cover) position(amx, view.cover, 500+art, 202);
    if (view.disc) position(amx, view.disc, 500+art, 358);
    if (view.missing) position(amx, view.missing, 443+art, 202);
    if (options.heading) position(amx, options.heading, 338+menu, 122);
    if (options.name) position(amx, options.name, 56+menu, 92);
    for (int i = 0; i <= SETTINGS_OPTION; ++i)
        if (options.items[i]) position(amx, options.items[i], 338+menu, 182+i*38);
    if (options.glow) position(amx, options.glow, 466+menu, 182+options.cursor*38);
    if (options.notice) position(amx, options.notice, 338+menu, 330);
    list_options_debug[0] = options.phase;
    list_options_debug[1] = options.selected;
    list_options_debug[2] = view.window_start;
    list_options_debug[3] = options.cursor;
    list_options_debug[4] = view.cover_tex;
    list_options_debug[5] = view.shown_disc_tex;
    list_options_debug[6] = options.started;
    list_options_debug[7] = real(t);
    list_options_debug[8] = view.root;
    list_options_debug[11] = options.bridge;
    list_options_debug[12] = options.menu_choice;
    list_options_debug[15] = options.camera[0];
    list_options_debug[16] = options.target[0];
    list_options_debug[17] = real(500+art);
    list_options_debug[18] = real(338+menu);
    list_options_debug[19] = real(56+rows);
    list_options_debug[25] = options.menu;
    list_options_debug[26] = view.cover;
    list_options_debug[27] = view.disc;
    list_options_debug[28] = view.selected;
}

static void options_notice(void *amx, const char *message, int offset, int *buffer)
{
    if (!options.notice) options.notice = label(amx, 1018, 330, 13);
    literal(buffer, message);
    text(amx, options.notice, offset);
}

static int options_bind(int count, int offset, int *buffer)
{
    options.selected = native(GET_PUBVAR, view.script, (int[]){8, view.album, SELECT_NAME});
    if (options.selected < 0 || options.selected >= count) return 0;
    options.album = view.album;
    options.count = view.catalog_count;
    buffer[0] = -1;
    native(GET_TITLE_DATA, view.script, (int[]){16, options.selected, 0, offset, 1});
    options.key = buffer[0];
    options_read(view.script, options.selected, TITLE_COLUMN, offset, buffer);
    for (int i = 0; i < TITLE_CELLS; ++i) options.title[i] = buffer[i];
    options_read(view.script, options.selected, 15, offset, buffer);
    for (int i = 0; i < TITLE_CELLS; ++i) options.url[i] = buffer[i];
    options.available = options.url[0] != 0;
    return 1;
}

static void options_begin(unsigned held)
{
    int offset, *buffer;
    if (view.phase != LIST || view.count <= 0 || view.selected < 0 || !view.eligible ||
        !(native(GET_SYSTEM, view.script, (int[]){4, 500}) & 4) ||
        !begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) return;
    if (!options_bind(view.count, offset, buffer)) {
        end_scratch(view.script, offset);
        return;
    }
    char path[SETTINGS_PATH_BYTES];
    options.has_settings = settings_path(options.url, path);
    options.footer = native(GET_SYSTEM, view.script, (int[]){4, 500});
    if (!options.heading) {
        options.heading = label(view.script, 1018, 122, 20);
        options.name = label(view.script, 736, 104, 17); /* Offscreen; geometry sets final Y. */
        for (int i = 0; i < STOCK_OPTION_COUNT; ++i) options.items[i] = label(view.script, 1018, 182+i*38, 16);
        literal(buffer, "Options"); text(view.script, options.heading, offset);
        const char *names[] = {"Information", "Add to Navigator Menu", "Delete"};
        for (int i = 0; i < STOCK_OPTION_COUNT; ++i) {
            literal(buffer, names[i]); text(view.script, options.items[i], offset);
        }
    }
    if (options.has_settings && !options.items[SETTINGS_OPTION]) {
        options.items[SETTINGS_OPTION] = label(view.script, 1018, 182+SETTINGS_OPTION*38, 16);
        literal(buffer, "Game Settings"); text(view.script, options.items[SETTINGS_OPTION], offset);
    }
    for (int i = 0; i < TITLE_CELLS; ++i) buffer[i] = options.title[i];
    int length = 0;
    while (length < 26 && buffer[length]) ++length;
    if (length == 26) {
        length = 23;
        while (length && (buffer[length]&0xc0) == 0x80) --length;
        literal(buffer+length, "...");
    }
    text(view.script, options.name, offset);
    if (options.glow && view.glow_tex) texture(view.script, options.glow, view.glow_tex);
    else if (options.glow)
        native(SET_COLOR, view.script, (int[]){20, options.glow, real(.1f), real(.3f), real(.6f), real(.5f)});
    if (options.notice) { literal(buffer, ""); text(view.script, options.notice, offset); }
    options.phase = OPT_ENTER;
    options.cursor = options.bridge = options.trigger = options.dialog = 0;
    options.buttons = held;
    options.started = collection_ticks();
    options_objects(view.script, 1);
    options_geometry(view.script, 0);
    if (valid(view.script, view.camera)) get_pos(view.script, view.camera, options.camera, offset, buffer);
    if (valid(view.script, view.target)) get_pos(view.script, view.target, options.target, offset, buffer);
    list_options_debug[9] = view.selected;
    list_options_debug[10] = artwork_debug[3];
    ++list_options_debug[20];
    end_scratch(view.script, offset);
}

static void options_close(void)
{
    options.phase = OPT_EXIT;
    options.started = collection_ticks();
    options.latch = 1;
}

static void options_frame(void *amx, unsigned held, int offset, int *buffer)
{
    unsigned now = collection_ticks(), pressed = held & ~options.buttons;
    options.buttons = held;
    if (options.phase == OPT_NATIVE && options.bridge >= 2) {
        /* The original popup exits with a transient zero footer. Keep the
         * pre-Options List mask until its controller resumes normal input. */
        options.bridge = options.trigger = options.dialog = 0;
        native(HIDE, amx, (int[]){4, view.focus_visual});
        native(HIDE_CHILDREN, amx, (int[]){4, view.focus_visual});
        options.phase = OPT_OPEN;
        options_objects(amx, 1);
        options.buttons = held;
        ++list_options_debug[23];
        if (!options_identity(offset, buffer)) options_close();
    }
    float t = 1;
    if (options.phase == OPT_ENTER || options.phase == OPT_EXIT) {
        unsigned elapsed = now-options.started;
        t = elapsed >= OPT_TICKS ? 1 : (float)elapsed/OPT_TICKS;
        t = t*t*(3-2*t);
        if (options.phase == OPT_EXIT) t = 1-t;
        if (elapsed >= OPT_TICKS) {
            if (options.phase == OPT_ENTER) options.phase = OPT_OPEN;
            else {
                options.phase = OPT_CLOSED;
                options_objects(amx, 0);
                ++list_options_debug[21];
            }
        }
    } else if (options.phase == OPT_OPEN) {
        int direction = ((held & DOWN) != 0)-((held & UP) != 0);
        if (direction && ((pressed & (UP|DOWN)) || (int)(now-options.repeat) >= 0)) {
            int next = options.cursor+direction;
            if (next >= 0 && next < STOCK_OPTION_COUNT+options.has_settings) options.cursor = next;
            options.repeat = now+((pressed & (UP|DOWN)) ? 32 : 10);
        }
        if (pressed & (CANCEL|OPTIONS)) options_close();
        else if (pressed & CONFIRM) {
            if (!options_identity(offset, buffer)) {
                options_notice(amx, "Selection changed", offset, buffer);
            } else if (options.cursor == SETTINGS_OPTION) {
                if (settings_open(amx, held, 0, offset, buffer)) return;
                options_notice(amx, "Settings unavailable", offset, buffer);
            } else if (options.cursor && !options.available) {
                options_notice(amx, "Not available for this entry", offset, buffer);
            } else {
                options.phase = OPT_NATIVE;
                options.bridge = options.trigger = 1;
                options.popup = options.menu = options.sent = 0;
                options_objects(amx, 0);
                ++list_options_debug[22];
            }
        }
    }
    for (int i = 0; i < STOCK_OPTION_COUNT+options.has_settings; ++i)
        if (options.items[i]) {
            float value = i && !options.available ? .45f : i == options.cursor ? 1 : .78f;
            color(amx, options.items[i], value, value, value);
        }
    options_geometry(amx, t);
    if (options.phase == OPT_NATIVE)
        selector_hide(amx);
    else if (options.phase)
        selector_label(amx, options.items[options.cursor], offset, buffer);
    else if (view.count > 0 && view.selected >= view.window_start)
        selector_label(amx, view.rows[view.selected-view.window_start], offset, buffer);
    if (options.phase != OPT_NATIVE)
        native(SET_SYSTEM, amx, (int[]){8, 500, options.phase ? 3 : view.catalog_count ? options.footer : 10});
}

static int options_contains(void *amx, int offset, const char *needle)
{
    int *p = address(amx, offset);
    if (!p) return 0;
    int packed = (unsigned)p[0] > 255;
    for (unsigned i = 0; i < 256; ++i) {
        unsigned c = packed ? ((unsigned)p[i/4] >> ((3-i%4)*8)) & 255 : (unsigned)p[i];
        if (!c) return 0;
        unsigned j = 0;
        while (needle[j] && i+j < 256) {
            unsigned at = i+j;
            c = packed ? ((unsigned)p[at/4] >> ((3-at%4)*8)) & 255 : (unsigned)p[at];
            if (c != (unsigned char)needle[j]) break;
            ++j;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static void options_attached(void *amx, const int *args)
{
    settings_carousel_attach(amx, args);
    if (!options.bridge || args[0] != 16 || !find_script(amx, 2788, 89048) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner)
        return;
    int owner = self(amx);
    if (amx == view.script && args[2] == 864) { /* original std_menu_core public */
        options.popup = args[1];
        options.menu = options.sent = 0;
        options.menu_choice = -1;
        if (options.bridge == 1) {
            if (options_contains(amx, args[4], "optmenu2"))
                options.menu_choice = options.cursor == 0 ? 0 : -1;
            else if (options_contains(amx, args[4], "optmenu1") || options_contains(amx, args[4], "optmenu4")) {
                const int original[] = {2, 0, 1};
                options.menu_choice = original[options.cursor];
            }
        }
        ++list_options_debug[24];
    } else if (owner == options.popup && args[2] == 408 && args[3] == 424) {
        options.menu = args[1];
    } else if (amx == view.script && (args[3] == 6420 || args[3] == 6652)) {
        /* Original Delete/Navigator dialog is visible over List's left art. */
        options.dialog = 1;
        forget(args[1]);
        native(SHOW, amx, (int[]){4, args[1]});
        native(SHOW_CHILDREN, amx, (int[]){4, args[1]});
    }
}

static void options_zero_pad(void *amx, const int *args)
{
    for (int i = 1; i <= 4; ++i) {
        int *p = address(amx, args[i]);
        if (p) *p = 0;
    }
}

static int options_pad(void *amx, const int *args)
{
    if (!view.script || view.phase != LIST) return 0;
    int owner = self(amx);
    if (options.bridge && owner == options.menu && find_script(amx, 1036, 27340)) {
        options_zero_pad(amx, args);
        if (options.sent < 2) {
            int offset, *buffer, choice = options.menu_choice;
            if (choice >= 0 && begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
                if (!options_identity(offset, buffer)) choice = -1;
                end_scratch(view.script, offset);
            } else if (choice >= 0) choice = -1;
            int *level = address(amx, args[1]), *edge = address(amx, args[2]);
            if (level && edge) {
                /* general_menu copies an internal cursor back to public select.
                 * Navigate its controller; writing the public value does not
                 * update its selected action object. Allow its focus to settle. */
                if (choice >= 0) {
                    int selected = native(GET_PUBVAR, view.script, (int[]){8, owner, SELECT_NAME});
                    unsigned now = collection_ticks();
                    if (options.sent == 1 && (int)(now-options.repeat) < 0)
                        return 1;
                    if (selected != choice) {
                        *level = *edge = selected < choice ? DOWN : UP;
                        options.sent = 1;
                        options.repeat = now+24;
                        return 1;
                    }
                }
                *level = *edge = choice >= 0 ? CONFIRM : CANCEL;
                options.sent = 2;
                options.bridge = choice >= 0 ? 2 : 3;
                ++list_options_debug[13];
            }
        }
        return 1;
    }
    if (owner != view.album && owner != view.category) return 0;
    int *edge = address(amx, args[2]);
    if (!options.phase && !options.latch && edge && (*edge & OPTIONS)) {
        int *level = address(amx, args[1]);
        options_begin(level ? (unsigned)*level : OPTIONS);
    }
    if (options.phase || options.latch) {
        int *level = address(amx, args[1]);
        unsigned held = level ? (unsigned)*level : 0;
        options_zero_pad(amx, args);
        if (options.trigger && owner == view.album) {
            options.trigger = 0;
            if (edge && level) *edge = *level = OPTIONS;
            ++list_options_debug[14];
        }
        if (!options.phase && !held) options.latch = 0;
        return 1;
    }
    return 0;
}

static int options_frozen(void *amx, const int *args)
{
    return options.phase && (args[1] == view.camera || args[1] == view.target) &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner;
}

int collection_position(void *amx, const int *args)
{
    return options_frozen(amx, args) ? 0 : native(SET_POSITION, amx, args);
}

int collection_move(void *amx, const int *args)
{
    return options_frozen(amx, args) ? 0 : native(ANIM_MOVE, amx, args);
}
