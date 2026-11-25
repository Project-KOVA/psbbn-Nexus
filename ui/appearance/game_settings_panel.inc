/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Shared settings panel. Carousel keeps the signed Options menu alive below it. */
enum { SETTINGS_CLOSED, SETTINGS_MAIN, SETTINGS_CORE, SETTINGS_DISPLAY, SETTINGS_COMPAT, SETTINGS_UNAVAILABLE };
static struct {
    int page, cursor, carousel, heading, rows[6], notice;
    int popup, menu, row, release;
    int popup_visible, popup_children, footer;
    unsigned buttons;
    char path[SETTINGS_PATH_BYTES];
    struct game_preferences value;
    const char *status;
} settings;

static const char *const settings_video[] = {
    "Game Default", "240p / 288p", "480p / 576p", "1080i (1x)", "1080i (2x)", "1080i (3x)"
};
static const char *const settings_modes[] = {"Fast reads", "Sync reads", "Unhook syscalls", "Emulate DVD-DL"};
static const unsigned char settings_bits[] = {1, 4, 8, 32};

static void settings_reset(void)
{
    volatile unsigned char *p = (volatile unsigned char *)&settings;
    for (unsigned i = 0; i < sizeof(settings); ++i) p[i] = 0;
}

static int settings_row_count(void)
{
    static const unsigned char counts[] = {0, 4, 3, SETTINGS_DISPLAY_COUNT, 5, 0};
    return counts[settings.page];
}

static void settings_objects(void *amx, int show)
{
    int count = settings_row_count();
    for (int i = 0; i < 6; ++i)
        if (settings.rows[i]) native(show && i < count ? SHOW : HIDE, amx, (int[]){4, settings.rows[i]});
    if (settings.heading) native(show ? SHOW : HIDE, amx, (int[]){4, settings.heading});
    if (settings.notice) native(show ? SHOW : HIDE, amx, (int[]){4, settings.notice});
}

static void settings_render(void *amx, int offset, int *buffer)
{
    const char *const headings[] = {"", "Game Settings", "Core", "Display", "Compatibility", "Game Settings"};
    const char *const core_names[] = {"Use Default (Neutrino)", "Neutrino", "OPL"};
    const char *const menu[] = {"Core", "Display", "Compatibility", "Reset to Defaults"};
    literal(buffer, headings[settings.page]); text(amx, settings.heading, offset);
    int count = settings_row_count();
    for (int i = 0; i < count; ++i) {
        const char *name = "";
        int checked = 0, disabled = 0;
        switch (settings.page) {
        case SETTINGS_MAIN:
            name = menu[i];
            break;
        case SETTINGS_CORE:
            name = core_names[i]; checked = settings.value.core == i; disabled = i == SETTINGS_CORE_OPL;
            break;
        case SETTINGS_DISPLAY:
            name = settings_video[i]; checked = settings.value.display == i;
            break;
        case SETTINGS_COMPAT:
            name = i ? settings_modes[i-1] : "Use Built-in Defaults";
            checked = i ? (settings.value.compatibility & settings_bits[i-1]) != 0 : !settings.value.compatibility;
            break;
        }
        int *out = buffer;
        while (*name) *out++ = (unsigned char)*name++;
        if (checked) { *out++ = ' '; *out++ = '*'; }
        *out = 0;
        text(amx, settings.rows[i], offset);
        float color_value = disabled ? .48f : settings.cursor == i ? 1 : .78f;
        color(amx, settings.rows[i], color_value, color_value, color_value);
    }
    literal(buffer, settings.status ? settings.status : ""); text(amx, settings.notice, offset);
    settings_objects(amx, 1);
    if (!count || (settings.page == SETTINGS_CORE && settings.cursor == SETTINGS_CORE_OPL)) selector_hide(amx);
    else selector_label(amx, settings.rows[settings.cursor], offset, buffer);
}

static int settings_open(void *amx, unsigned held, int carousel, int offset, int *buffer)
{
    if (!settings.heading) settings.heading = label(amx, 338, 122, 20);
    for (int i = 0; i < 6; ++i)
        if (!settings.rows[i]) settings.rows[i] = label(amx, 338, 162+i*30, 16);
    if (!settings.notice) settings.notice = label(amx, 338, 362, 13);
    if (!settings.heading || !settings.notice || !settings.rows[0] || !settings.rows[1] ||
        !settings.rows[2] || !settings.rows[3] || !settings.rows[4] || !settings.rows[5]) {
        settings_objects(amx, 0);
        return 0;
    }
    settings.carousel = carousel;
    settings.buttons = held | CONFIRM;
    settings.cursor = 0;
    settings.status = 0;
    settings.footer = native(GET_SYSTEM, amx, (int[]){4, 500});
    settings.page = SETTINGS_MAIN;
    if (!settings_path(options.url, settings.path)) {
        settings.page = SETTINGS_UNAVAILABLE;
        settings.status = "Unavailable for this entry";
    } else if (!settings_load(settings.path, &settings.value)) {
        settings.status = "Saved settings could not be read";
    }
    if (carousel) {
        int *popup = object_pointer(settings.popup);
        settings.popup_visible = popup && popup[0x3c/4];
        settings.popup_children = popup && popup[0x40/4];
        native(HIDE, amx, (int[]){4, settings.popup});
        native(HIDE_CHILDREN, amx, (int[]){4, settings.popup});
        native(SHOW, amx, (int[]){4, view.root});
    } else {
        options_objects(amx, 0);
        if (options.name) native(SHOW, amx, (int[]){4, options.name});
    }
    native(SET_SYSTEM, amx, (int[]){8, 500, settings.page == SETTINGS_UNAVAILABLE ? 2 : 3});
    settings_render(amx, offset, buffer);
    return 1;
}

static void settings_close(void *amx, unsigned held, int offset, int *buffer)
{
    settings_objects(amx, 0);
    selector_hide(amx);
    settings.page = SETTINGS_CLOSED;
    native(SET_SYSTEM, amx, (int[]){8, 500, settings.footer});
    if (settings.carousel) {
        if (valid(amx, settings.popup)) {
            if (settings.popup_visible) native(SHOW, amx, (int[]){4, settings.popup});
            if (settings.popup_children) native(SHOW_CHILDREN, amx, (int[]){4, settings.popup});
        }
        native(HIDE, amx, (int[]){4, view.root});
        settings.release = 1;
    } else {
        options_objects(amx, 1);
        options.buttons = held;
        selector_label(amx, options.items[options.cursor], offset, buffer);
    }
}

static void settings_frame(void *amx, unsigned held, int offset, int *buffer)
{
    if (!options_identity(offset, buffer) || (settings.carousel && !valid(amx, settings.menu))) {
        settings_close(amx, held, offset, buffer);
        if (!settings.carousel) options_close();
        return;
    }
    unsigned pressed = held & ~settings.buttons;
    settings.buttons = held;
    if (!(pressed & (UP | DOWN | CANCEL | CONFIRM))) return;
    if (pressed & CANCEL) {
        if (settings.page == SETTINGS_MAIN || settings.page == SETTINGS_UNAVAILABLE) {
            settings_close(amx, held, offset, buffer);
            return;
        }
        settings.cursor = settings.page-SETTINGS_CORE;
        settings.page = SETTINGS_MAIN;
    } else if (pressed & (UP | DOWN)) {
        int next = settings.cursor + ((pressed & DOWN) != 0) - ((pressed & UP) != 0);
        if (next >= 0 && next < settings_row_count()) settings.cursor = next;
    } else if (settings.page != SETTINGS_UNAVAILABLE) {
        struct game_preferences updated = settings.value;
        int i = settings.cursor;
        settings.status = 0;
        if (settings.page == SETTINGS_MAIN && i < 3) {
            settings.page = SETTINGS_CORE+i;
            settings.cursor = i == 0 ? settings.value.core : i == 1 ? settings.value.display : 0;
            settings_render(amx, offset, buffer);
            return;
        }
        switch (settings.page) {
        case SETTINGS_MAIN:
            updated = (struct game_preferences){0, 0, 0};
            break;
        case SETTINGS_CORE:
            if (i == SETTINGS_CORE_OPL) {
                settings.status = "OPL is unavailable";
                settings_render(amx, offset, buffer);
                return;
            }
            updated.core = i;
            break;
        case SETTINGS_DISPLAY:
            updated.display = i;
            break;
        case SETTINGS_COMPAT:
            updated.compatibility = i ? updated.compatibility ^ settings_bits[i-1] : 0;
            break;
        }
        if (settings_save(settings.path, updated)) settings.value = updated;
        else settings.status = "Could not save settings";
    }
    settings_render(amx, offset, buffer);
}

static void settings_carousel_attach(void *amx, const int *args)
{
    if (view.phase != COLLECTION || !view.library_page || !view.script || settings.page ||
        args[0] != 16 || !find_script(amx, 2788, 89048) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner) return;
    if (amx == view.script && args[2] == 864) {
        settings.menu = settings.popup = settings.release = 0;
        if (options_contains(amx, args[4], "optmenu1")) settings.row = 3;
        else if (options_contains(amx, args[4], "optmenu2")) settings.row = 1;
        else if (options_contains(amx, args[4], "optmenu4")) settings.row = 4;
        else return;
        settings.popup = args[1];
    } else if (settings.popup && self(amx) == settings.popup && args[2] == 408 && args[3] == 424) {
        settings.menu = args[1];
    }
}

static int settings_carousel_pad(void *amx, const int *args)
{
    if (view.phase != COLLECTION || !view.library_page || !settings.menu ||
        self(amx) != settings.menu || !find_script(amx, 1036, 27340) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner || !valid(view.script, settings.popup)) return 0;
    int *level = address(amx, args[1]), *edge = address(amx, args[2]);
    unsigned held = level ? (unsigned)*level : 0;
    if (settings.page || settings.release) {
        if (!settings.page && !(held & (CANCEL | CONFIRM))) settings.release = 0;
        options_zero_pad(amx, args);
        return 1;
    }
    if (!edge || !(*edge & CONFIRM) ||
        native(GET_PUBVAR, view.script, (int[]){8, settings.menu, SELECT_NAME}) != settings.row) return 0;
    int offset, *buffer;
    if (begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
        if (options_bind(view.catalog_count, offset, buffer))
            settings_open(view.script, held, 1, offset, buffer);
        end_scratch(view.script, offset);
    }
    options_zero_pad(amx, args); /* No signed action exists for this last row. */
    return 1;
}
