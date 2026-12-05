/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Shared settings panel. Carousel keeps the signed Options menu alive below it. */
enum { SETTINGS_CLOSED, SETTINGS_MAIN, SETTINGS_CORE, SETTINGS_DISPLAY, SETTINGS_COMPAT, SETTINGS_UNAVAILABLE, SETTINGS_CARD, SETTINGS_LOGO, SETTINGS_PS1_CARD, SETTINGS_PS1_DISCS, SETTINGS_LAUNCH_DISC };
static int collection_boot_disc(void *amx,const int *uri,unsigned disc);
enum { SETTINGS_MAX_ROWS = 7, SETTINGS_LOGO_ROW = 5, PS1_DISC_ASSIGNMENT_ROW = 3 };
enum { SETTINGS_TITLE_MS = 140, SETTINGS_ROWS_MS = 120 };
enum { APPEARANCE_SET_COLOR = 0xa00600, APPEARANCE_ANIM_COLOR = 0xa00610 };
static struct {
    int page, cursor, carousel, root, heading, rows[SETTINGS_MAX_ROWS], notice;
    int popup, menu, row, release, favorite, cancel, read_only, navigator_option, disc_count;
    int popup_visible, popup_children, footer;
    int stock_root, stock_menu, stock_page, stock_item, stock_rows[SETTINGS_MAX_ROWS], stock_release;
    int stock_focus, stock_focus_target, stock_focus_pending;
    int accent, option_accent, option_focus_accent;
    int popup_pose[3];
    int option_item, option_rows[5], option_row, pending_row;
    unsigned pending_button;
    unsigned buttons, stock_direction, option_direction;
    char path[SETTINGS_PATH_BYTES];
    struct game_preferences value;
    const char *status;
    int opl_available, default_core, default_card, save_pending;
    int ps1_card, ps1_choice, ps1_default_choice, ps1_physical_available;
} settings;

static const char *const settings_video[] = {
    "Game Default", "240p / 288p", "480p / 576p", "1080i (1x)", "1080i (2x)", "1080i (3x)"
};
static const struct compatibility_mode {
    const char *label;
    unsigned char bit;
} settings_modes[] = {
    {"Mode 0 - Fast Reads", 0x01},
    {"Mode 2 - Synchronous Reads", 0x04},
    {"Mode 3 - Unhook Syscalls", 0x08},
    {"Mode 5 - Emulate DVD-DL", 0x20},
    {"Mode 7 - Fix Game Buffer Overrun", NX_NEUTRINO_MODE7},
};
static const char *const opl_video[] = {"Game Default", "480p", "576p", "720p", "1080i (Field)", "1080i (Frame)"};
static const struct compatibility_mode opl_modes[] = {
    {"Mode 1 - Accurate Reads", 0x01},
    {"Mode 2 - Synchronous Reads", 0x02},
    {"Mode 3 - Unhook Syscalls", 0x04},
    {"Mode 4 - Skip Videos", 0x08},
    {"Mode 5 - Emulate DVD-DL", 0x10},
    {"Mode 6 - Disable IGR", NX_RETURN_DISABLE},
};
static const char *const settings_headings[] = {
    "", "Game Settings", "Core", "Display", "Compatibility", "Game Settings", "Memory Card", "Show PS2 Logo", "PS1 Game Settings", "Disc Assignment", "Launch Disc"
};

static const struct {
    const char *link, *texture;
    float rgb[2][3];
} menu_accents[] = {
    /* Enabled and disabled Menu Accents colors from save_appearance.S. */
#define MENU_ACCENT(name) "../accents/" name, "/opt0/bn/nexus/appearance/settings-focus-" name ".tm2"
    {MENU_ACCENT("amber"), {{1.0f, .64f, .16f}, {.42f, .24f, .055f}}},
    {MENU_ACCENT("violet"), {{.77f, .53f, 1.0f}, {.27f, .14f, .43f}}},
    {MENU_ACCENT("green"), {{.32f, 1.0f, .55f}, {.07f, .38f, .17f}}},
    {MENU_ACCENT("red"), {{1.0f, .20f, .13f}, {.43f, .055f, .035f}}},
#undef MENU_ACCENT
};
static int menu_accent_textures[sizeof(menu_accents) / sizeof(menu_accents[0])];

static int menu_read_accent(void)
{
    static const char path[] = "/opt0/bn/nexus/appearance/state/accents";
    char target[24];
    int size = collection_settings_syscall(4085, (uintptr_t)path, (uintptr_t)target, sizeof(target));
    if (size <= 0 || size >= (int)sizeof(target)) return 0;
    target[size] = 0;
    for (unsigned i = 0; i < sizeof(menu_accents) / sizeof(menu_accents[0]); ++i) {
        const char *link = menu_accents[i].link;
        int j = 0;
        while (target[j] && target[j] == link[j]) ++j;
        if (!target[j] && !link[j]) return i + 1;
    }
    return 0; /* Classic Blue, including missing or unrecognized state. */
}

static void menu_accent_rgb(int *args, int accent, int disabled)
{
    const float *rgb = menu_accents[accent-1].rgb[disabled];
    for (int i = 0; i < 3; ++i) args[2+i] = real(rgb[i]);
}

static int menu_accent_texture(int accent)
{
    if (!accent) return 0;
    int index = accent-1;
    int *loaded = &menu_accent_textures[index];
    if (*loaded <= 0)
        *loaded = guest_call(0x5b29e8, (void *)menu_accents[index].texture, 0, 0, 0);
    return *loaded > 0 ? *loaded ^ (int)0x89f974c3 : 0;
}

/* The signed Navigator list supplies these colors at creation and on fades. */
static int navigator_row_accent(void *amx, const int *args, unsigned site, int *disabled)
{
    if (next_instruction(amx) != site || !find_script(amx, 820, 9240)) return 0;
    /* Compare the script's exact AMX cells. The R5900 compiler rounds some
     * decimal literals differently from the signed script and the host. */
    *disabled = args[2] == 0x3cf5c28f && args[3] == 0x3e3851ec && args[4] == 0x3eb851ec;
    if (!*disabled && (args[2] != 0x3e5c28f6 || args[3] != 0x3f353f7d || args[4] != 0x3f7fbe77))
        return 0;
    return menu_read_accent();
}

static int settings_uses_opl(void)
{
    return settings_effective_core(settings.value.core, settings.default_core, settings.opl_available) == SETTINGS_CORE_OPL;
}

static void settings_reset(void)
{
    volatile unsigned char *p = (volatile unsigned char *)&settings;
    for (unsigned i = 0; i < sizeof(settings); ++i) p[i] = 0;
}

#include "disc_assignment.inc"
static int settings_game_row_count(void)
{
    if (settings.page == SETTINGS_COMPAT)
        return 1 + (settings_uses_opl() ? sizeof(opl_modes) / sizeof(*opl_modes) :
                    sizeof(settings_modes) / sizeof(*settings_modes));
    static const unsigned char counts[] = {0, 4, 3, SETTINGS_DISPLAY_COUNT, 0, 0, 3, 3, 4};
    return counts[settings.page] + 3 * (settings.page == SETTINGS_MAIN && settings.opl_available);
}

static int settings_row_count(void)
{
    if (settings.page == SETTINGS_LAUNCH_DISC) return settings.disc_count;
    if (settings.page == SETTINGS_PS1_DISCS) return disc_choice.count ? 3 + disc_choice.count : 1;
    return settings_game_row_count();
}

static int settings_stock_enabled(void)
{
    return NEXUS_OEM_GAME_SETTINGS && settings.carousel && view.ordered_options;
}

static int popup_accent(void *amx, int *game_settings)
{
    *game_settings = 0;
    if ((!settings.stock_root && !settings.option_accent) || !find_script(amx, 2788, 89048) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner) return 0;
    int owner = self(amx);
    *game_settings = settings.stock_root && owner == settings.stock_root;
    if (*game_settings) return settings.accent;
    return settings.popup && owner == settings.popup ? settings.option_accent : 0;
}

static int navigator_option_available(void)
{
    return settings.navigator_option && navigator_game_supported(options.url);
}

int collection_settings_set_color(void *amx, const int *args)
{
    if (args[0] == 20) {
        int disabled;
        int accent = navigator_row_accent(amx, args, 0x68c, &disabled);
        if (accent) {
            int tinted[] = {20, args[1], 0, 0, 0, args[5]};
            menu_accent_rgb(tinted, accent, disabled);
            return native(SET_COLOR, amx, tinted);
        }
        unsigned site = next_instruction(amx);
        if (site == 0x2ef4 || site == 0x5850) {
            int game_settings;
            accent = popup_accent(amx, &game_settings);
            if (accent) {
                /* The signed label controller reads this RGB back for its row fades. */
                int row = settings.option_item - 1;
                disabled = !game_settings && site == 0x5850 && row >= OPTION_NAVIGATOR &&
                           !(row == OPTION_NAVIGATOR && navigator_option_available()) &&
                           !(row == OPTION_DELETE && settings.disc_count) &&
                           (settings.read_only || options_unavailable(row));
                int tinted[] = {20, args[1], 0, 0, 0, args[5]};
                menu_accent_rgb(tinted, accent, disabled);
                return native(SET_COLOR, amx, tinted);
            }
        }
    }
    return native(APPEARANCE_SET_COLOR, amx, args);
}

int collection_settings_title_fade(void *amx, const int *args)
{
    if (args[0] == 32) {
        int disabled;
        int accent = navigator_row_accent(amx, args, 0x19f8, &disabled);
        if (accent) {
            int fade[] = {32, args[1], 0, 0, 0, args[5], args[6], args[7], args[8]};
            menu_accent_rgb(fade, accent, disabled);
            return native(ANIM_COLOR, amx, fade);
        }
    }
    unsigned site = next_instruction(amx);
    if (args[0] == 32 && (site == 0x2f4c || site == 0x45f4)) {
        int game_settings;
        int accent = popup_accent(amx, &game_settings);
        if (!accent && (!game_settings || site != 0x2f4c))
            return native(APPEARANCE_ANIM_COLOR, amx, args);
        int fade[] = {32, args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8]};
        if (game_settings && site == 0x2f4c && fade[6] == real(300)) fade[6] = real(SETTINGS_TITLE_MS);
        if (accent) {
            menu_accent_rgb(fade, accent, 0);
            return native(ANIM_COLOR, amx, fade);
        }
        return native(APPEARANCE_ANIM_COLOR, amx, fade);
    }
    return native(APPEARANCE_ANIM_COLOR, amx, args);
}

static void settings_row_animation(void *amx, const int *args)
{
    if (!settings.stock_menu || next_instruction(amx) != 0x35c0 ||
        !find_script(amx, 1036, 27340) || self(amx) != settings.stock_menu ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner || args[1] != option("ANIM"))
        return;
    int *duration = address(amx, args[2]);
    if (duration && *duration == real(200)) *duration = real(SETTINGS_ROWS_MS);
}

static void settings_accent_glow(void *amx)
{
    int focus = settings.stock_focus;
    if (!settings.accent || !valid(amx, focus)) return;
    int tex = menu_accent_texture(settings.accent);
    if (!tex) return;
    /* Replace the texture only. The signed controller owns color animation,
     * pulse, positioning and the geometry of the glow. */
    texture(amx, focus, tex);
}

static void settings_focus(void *amx, int show)
{
    int focus = settings.stock_focus;
    if (valid(amx, focus)) {
        native(show ? SHOW : HIDE, amx, (int[]){4, focus});
        native(show ? SHOW_CHILDREN : HIDE_CHILDREN, amx, (int[]){4, focus});
    }
}

static void options_focus_color(void *amx, int focus, const int *binding)
{
    int accent = 0;
    if (!settings.page && settings.option_accent && binding && binding[0] && binding[1] == option("LABL") &&
        valid(amx, settings.popup)) {
        for (int row = 0; row < OPTION_COUNT; ++row) {
            if (settings.option_rows[row] == binding[0]) {
                accent = settings.option_accent;
                break;
            }
        }
    }
    if (accent == settings.option_focus_accent) return;
    int tex = accent ? menu_accent_texture(accent) : native(IMG_RESOURCE, amx, (int[]){4, 10});
    if (!tex) return;
    texture(amx, focus, tex);
    settings.option_focus_accent = accent;
}

static void settings_focus_received(void *amx)
{
    if ((!settings.stock_focus_target && !settings.option_accent && !settings.option_focus_accent) ||
        next_instruction(amx) != 0x650 || !find_script(amx, 868, 12580) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner)
        return;
    int focus = self(amx);
    if (focus && focus == view.focus_visual) {
        options_focus_color(amx, focus, address(amx, 0));
        return;
    }
    if (!settings.stock_focus_target || focus != settings.stock_focus) return;
    /* The signed loop has drained its queue. Check both FOC0 fields and the
     * same RECT packet it will read before positioning the glow. */
    int *binding = address(amx, 0);
    int target = binding ? binding[0] : 0;
    if (!binding || target != settings.stock_focus_target || !valid(amx, target) ||
        binding[1] != option("LABL")) {
        settings_focus(amx, 0);
        settings.stock_focus_target = 0;
        settings.stock_focus_pending = 0;
        return;
    }
    if (!settings.stock_focus_pending) return;
    int offset, *rect;
    if (!begin_scratch(amx, 5, &offset, &rect)) {
        settings_focus(amx, 0);
        settings.stock_focus_pending = 1;
        return;
    }
    for (int i = 0; i < 5; ++i) rect[i] = 0;
    native(GET_OPTION_PACKET, amx, (int[]){16, target, option("RECT"), offset, 5});
    int ready = rect[0] && rect[3] > 0 && rect[4] > 0;
    end_scratch(amx, offset);
    settings.stock_focus_pending = !ready;
    settings_focus(amx, ready);
}

static void settings_objects(void *amx, int show)
{
    if (settings.root) {
        native(show ? SHOW : HIDE, amx, (int[]){4, settings.root});
        native(show ? SHOW_CHILDREN : HIDE_CHILDREN, amx, (int[]){4, settings.root});
    }
    int count = settings_row_count();
    for (int i = 0; i < SETTINGS_MAX_ROWS; ++i)
        if (settings.rows[i]) native(show && i < count ? SHOW : HIDE, amx, (int[]){4, settings.rows[i]});
    if (settings.heading) native(show ? SHOW : HIDE, amx, (int[]){4, settings.heading});
    if (settings.notice) native(show ? SHOW : HIDE, amx, (int[]){4, settings.notice});
}

static const char *settings_row_name(int i, int *checked, int *disabled)
{
    const char *const core_names[] = {settings.default_core == SETTINGS_CORE_OPL && settings.opl_available ?
        "Use Default (OPL)" : "Use Default (Neutrino)", "Neutrino", "OPL"};
    const char *const menu[] = {"Core", "Display", "Compatibility", "Reset to Defaults"};
    const char *const card_names[] = {settings.default_card == CARD_SHARED ? "Use Default (Shared 64 MB)" :
        "Use Default (Physical)", "Physical Memory Card", "Shared 64 MB"};
    static const char *const logo_names[] = {"Use Default", "On", "Off"};
    int opl = settings_uses_opl();
    unsigned compatibility = opl ? settings.value.opl_compatibility : settings.value.compatibility;
    *checked = *disabled = 0;
    switch (settings.page) {
    case SETTINGS_LAUNCH_DISC: {
        static const char *const names[] = {"Disc 1","Disc 2","Disc 3","Disc 4"};
        return names[i];
    }
    case SETTINGS_MAIN:
        if (settings.opl_available && i == 3) return "Memory Card";
        if (settings.opl_available && i == 4) {
            *checked = settings.value.disable_return;
            return "Disable In-game Return";
        }
        if (settings.opl_available && i == SETTINGS_LOGO_ROW) return "Show PS2 Logo";
        return menu[i >= 3 ? 3 : i];
    case SETTINGS_CORE:
        *checked = settings.value.core == i;
        *disabled = i == SETTINGS_CORE_OPL && !settings.opl_available;
        return core_names[i];
    case SETTINGS_DISPLAY:
        *checked = (opl ? settings.value.opl_display : settings.value.display) == i;
        return opl ? opl_video[i] : settings_video[i];
    case SETTINGS_COMPAT: {
        if (!i) {
            *checked = !compatibility;
            return "Use Built-in Defaults";
        }
        const struct compatibility_mode *mode = opl ? &opl_modes[i-1] : &settings_modes[i-1];
        *checked = mode->bit == NX_RETURN_DISABLE ? settings.value.disable_return :
            (compatibility & mode->bit) != 0;
        return mode->label;
    }
    case SETTINGS_CARD:
        *checked = settings.value.card == i;
        return card_names[i];
    case SETTINGS_LOGO:
        *checked = settings.value.logo == i;
        return logo_names[i];
    case SETTINGS_PS1_CARD:
        if (i == PS1_DISC_ASSIGNMENT_ROW) return "Disc Assignment";
        *checked = settings.ps1_choice == i;
        if (i == NX_PS1_USE_PHYSICAL) {
            *disabled = !settings.ps1_physical_available;
            if (*disabled) *checked = 0;
            return *disabled ? "Physical Card (Unavailable)" : "Physical Memory Card";
        }
        if (i == NX_PS1_USE_DEFAULT)
            return settings.ps1_default_choice == NX_PS1_USE_PHYSICAL ? "Use Default (Physical)" : "Use Default (Virtual)";
        return "Virtual Memory Card";
    case SETTINGS_PS1_DISCS:
        return settings_set_row(i, checked, disabled);
    default:
        return "Back";
    }
}

static int settings_stock_dom(void *amx, const int *args)
{
    if (!settings.stock_root || self(amx) != settings.stock_root || !entry_file(amx, args[2], "label"))
        return 0;
    const char *name = 0;
    int checked = 0, disabled;
    if (entry_file(amx, args[3], "NX Settings Title")) {
        name = settings_headings[settings.page];
    } else {
        char marker[] = "NX Settings Row 0";
        int count = settings_row_count();
        for (int i = 0; i < (count ? count : 1); ++i) {
            marker[16] = '0'+i;
            if (entry_file(amx, args[3], marker)) {
                name = settings_row_name(i, &checked, &disabled);
                break;
            }
        }
    }
    if (!name) return 0;
    int *output = address(amx, args[3]);
    if (!output) return 0;
    unsigned length = 0;
    packed_text(output, &length, name);
    if (checked) packed_text(output, &length, " *");
    packed_byte(output, &length, 0);
    return 1;
}

static void settings_destroy_stock_page(void *amx)
{
    if (valid(amx, settings.stock_root))
        native(DESTROY, amx, (int[]){4, settings.stock_root});
    settings.stock_root = settings.stock_menu = settings.stock_item = settings.stock_page = 0;
    for (int row = 0; row < SETTINGS_MAX_ROWS; ++row) settings.stock_rows[row] = 0;
    settings.stock_focus_target = settings.stock_focus_pending = 0;
}

static const char *settings_notice(void)
{
    if (settings.save_pending) return "Saving settings...";
    if (settings.status) return settings.status;
    if (settings.page != SETTINGS_PS1_CARD) return 0;
    if (settings.ps1_card < 0 || settings.ps1_choice < 0) return "Saved card choice could not be read";
    int choice = settings.ps1_choice == NX_PS1_USE_DEFAULT ? settings.ps1_default_choice : settings.ps1_choice;
    if (settings.ps1_physical_available && choice == NX_PS1_USE_PHYSICAL)
        return settings.ps1_card & NX_PS1_CARD_SHARED ?
            "Slot 1 physical. Slot 2 shared VMC." : "Slot 1 physical. Slot 2 game's VMC.";
    return settings.ps1_card & NX_PS1_CARD_SHARED ? "Using Shared PS1 VMC Pair" : "Using this game's saved cards";
}

static void settings_render(void *amx, int offset, int *buffer)
{
    int count = settings_row_count();
    const char *status = settings_notice();
    if (settings_stock_enabled()) {
        if (settings.stock_page != settings.page) {
            settings_focus(amx, 0);
            settings_destroy_stock_page(amx);
            int parent = native(DISP_2D, amx, (int[]){4, 0});
            int root = native(CREATE_NULL, amx, (int[]){4, parent});
            if (root <= 0) {
                literal(buffer, "Could not open settings menu");
                text(amx, settings.notice, offset);
                return;
            }
            forget(root);
            settings.stock_root = root;
            settings.stock_page = settings.page;
            settings.stock_release = 1;
            native(SET_POSITION, amx, (int[]){20, root, settings.popup_pose[0], settings.popup_pose[1],
                                              settings.popup_pose[2], 0});
            int *end = literal(buffer, "title = ; group = nexus-settings-");
            *end++ = '0'+(count ? count : 1);
            end = literal(end, " ; id = nexus-setting-");
            *end++ = '0'+settings.cursor;
            *end = 0;
            native(ATTACH_SCRIPT, amx, (int[]){16, root, 864, 880, offset});
            native(SEND_MESSAGE, amx, (int[]){24, root, option("INIT"), view.owner, 1, 0, 0});
        }
        literal(buffer, status ? status : "");
        text(amx, settings.notice, offset);
        native(SHOW, amx, (int[]){4, settings.root});
        native(SHOW_CHILDREN, amx, (int[]){4, settings.root});
        native(SHOW, amx, (int[]){4, settings.notice});
        return;
    }
    literal(buffer, settings_headings[settings.page]); text(amx, settings.heading, offset);
    color(amx, settings.heading, 1, 1, 1);
    for (int i = 0; i < count; ++i) {
        int checked, disabled;
        const char *name = settings_row_name(i, &checked, &disabled);
        int *out = buffer;
        while (*name) *out++ = (unsigned char)*name++;
        if (checked) { *out++ = ' '; *out++ = '*'; }
        *out = 0;
        text(amx, settings.rows[i], offset);
        float color_value = disabled ? .48f : settings.cursor == i ? 1 : .78f;
        color(amx, settings.rows[i], color_value, color_value, color_value);
    }
    literal(buffer, status ? status : ""); text(amx, settings.notice, offset);
    color(amx, settings.notice, .85f, .9f, 1);
    settings_objects(amx, 1);
    if (!count || (settings.page == SETTINGS_CORE && settings.cursor == SETTINGS_CORE_OPL && !settings.opl_available)) selector_hide(amx);
    else selector_label(amx, settings.rows[settings.cursor], offset, buffer);
}

static int settings_open_panel(void *amx, unsigned held, int carousel, int offset, int *buffer,int pick_disc)
{
    settings.carousel = carousel;
    int stock = settings_stock_enabled();
    if (!settings.root) {
        int parent = native(DISP_2D, amx, (int[]){4, 0});
        settings.root = native(CREATE_NULL, amx, (int[]){4, parent});
        if (settings.root <= 0) { settings.root = 0; return 0; }
        forget(settings.root);
    }
    if (!settings.notice) settings.notice = label_under(amx, settings.root, 338, 385, 13);
    if (!settings.notice) return 0;
    if (stock) {
        settings.stock_focus = selector_create(amx, offset, buffer);
        if (!settings.stock_focus) return 0;
        settings_focus(amx, 0);
        settings.stock_direction = held & (UP | DOWN);
    }
    if (!stock) {
        if (!settings.heading) settings.heading = label_under(amx, settings.root, 338, 122, 20);
        int ready = settings.heading != 0;
        for (int i = 0; i < SETTINGS_MAX_ROWS; ++i) {
            if (!settings.rows[i]) settings.rows[i] = label_under(amx, settings.root, 338, 162+i*30, 16);
            ready &= settings.rows[i] != 0;
        }
        if (!ready) {
            settings_objects(amx, 0);
            return 0;
        }
    }
    settings.buttons = held | CONFIRM;
    settings.accent = stock ? menu_read_accent() : 0;
    if (stock) {
        int tint[] = {20, settings.notice, real(1), real(1), real(1), real(1)};
        if (settings.accent) menu_accent_rgb(tint, settings.accent, 0);
        native(SET_COLOR, amx, tint);
    }
    settings.cursor = 0;
    settings.status = 0;
    settings.footer = native(GET_SYSTEM, amx, (int[]){4, 500});
    int ps1 = settings_ps1_card_path(options.url, settings.path);
    int supported = !ps1 && settings_path(options.url, settings.path);
    settings.opl_available = NEXUS_OPL_PREVIEW && supported;
    settings_save_poll();
    settings.save_pending = supported && settings_save_pending(settings.path);
    settings.default_core = settings.save_pending ? settings_write.default_core :
        settings.opl_available ? settings_default_core() : SETTINGS_CORE_NEUTRINO;
    settings.default_card = settings.save_pending ? settings_write.default_card :
        settings.opl_available ? settings_default_card() : CARD_PHYSICAL;
    settings.page = SETTINGS_MAIN;
    if (ps1 && pick_disc) {
        settings.page = SETTINGS_LAUNCH_DISC;
    } else if (ps1) {
        settings.page = SETTINGS_PS1_CARD;
        settings.ps1_card = settings_ps1_card_load(settings.path);
        settings.ps1_choice = settings_ps1_title_choice(settings.path, settings.ps1_card);
        settings.ps1_default_choice = settings_ps1_default_card();
        settings.disc_count = settings_group_count();
        settings.ps1_physical_available = settings_ps1_physical_available();
    } else if (!supported) {
        settings.page = SETTINGS_UNAVAILABLE;
        settings.status = "Unavailable for this entry";
    } else if (settings.save_pending) {
        settings.value = settings_write.previous;
    } else if (!settings_load(settings.path, &settings.value)) {
        settings.status = "Saved settings could not be read";
    } else if (settings_write.result == SETTINGS_SAVE_FAILED && settings_same_save(settings.path)) {
        settings.status = "Could not save settings";
    }
    if (carousel) {
        int *popup = object_pointer(settings.popup);
        settings.option_row = native(GET_PUBVAR, amx, (int[]){8, settings.menu, SELECT_NAME});
        if (stock) get_pos(amx, settings.popup, settings.popup_pose, offset, buffer);
        settings.popup_visible = popup && popup[0x3c/4];
        settings.popup_children = popup && popup[0x40/4];
        native(HIDE, amx, (int[]){4, settings.popup});
        native(HIDE_CHILDREN, amx, (int[]){4, settings.popup});
        if (stock) {
            if (valid(amx, view.focus_visual)) {
                native(HIDE, amx, (int[]){4, view.focus_visual});
                native(HIDE_CHILDREN, amx, (int[]){4, view.focus_visual});
            }
            settings_accent_glow(amx);
        } else options_focus(amx, 0);
    } else {
        options_objects(amx, 0);
        if (options.name) native(SHOW, amx, (int[]){4, options.name});
    }
    native(SET_SYSTEM, amx, (int[]){8, 500, settings.page == SETTINGS_UNAVAILABLE && !stock ? 2 : 3});
    settings_render(amx, offset, buffer);
    return 1;
}

static int settings_open(void *amx,unsigned held,int carousel,int offset,int *buffer)
{
    return settings_open_panel(amx,held,carousel,offset,buffer,0);
}
static void settings_close(void *amx, unsigned held, int offset, int *buffer)
{
    settings_destroy_stock_page(amx);
    settings.accent = 0;
    if (valid(amx, settings.stock_focus))
        native(DESTROY, amx, (int[]){4, settings.stock_focus});
    settings.stock_focus = 0;
    settings.pending_button = 0;
    settings_objects(amx, 0);
    selector_hide(amx);
    settings.page = SETTINGS_CLOSED;
    native(SET_SYSTEM, amx, (int[]){8, 500, settings.footer});
    if (settings.carousel) {
        if (valid(amx, settings.popup)) {
            if (settings.popup_visible) native(SHOW, amx, (int[]){4, settings.popup});
            if (settings.popup_children) native(SHOW_CHILDREN, amx, (int[]){4, settings.popup});
            int row = settings.option_row;
            if (row >= 0 && row < OPTION_COUNT && valid(amx, settings.option_rows[row]) &&
                valid(amx, view.focus_visual)) {
                selector_bind(amx, view.focus_visual, settings.option_rows[row]);
                native(SHOW, amx, (int[]){4, view.focus_visual});
                native(SHOW_CHILDREN, amx, (int[]){4, view.focus_visual});
            } else {
                options_focus(amx, 1);
            }
        }
        settings.release = 1;
        settings.option_direction = held & (UP | DOWN);
    } else {
        options_objects(amx, 1);
        options.buttons = held;
        selector_label(amx, options.items[options.cursor], offset, buffer);
    }
}

static int settings_save_finished(void)
{
    if (!settings.save_pending || settings_write.pid) return 0;
    settings.save_pending = 0;
    if (settings_write.result == SETTINGS_SAVE_DONE) {
        settings.value = settings_write.value;
        settings.status = 0;
        /* Let the signed menu read the new labels at attachment. Its current
         * row objects and focus binding stay private to their controller. */
        settings.stock_page = SETTINGS_CLOSED;
    } else {
        settings.status = "Could not save settings";
    }
    return 1;
}

static void settings_frame(void *amx, unsigned held, int offset, int *buffer)
{
    if (!options_identity(offset, buffer) || (settings.carousel && !valid(amx, settings.menu))) {
        settings_close(amx, held, offset, buffer);
        if (!settings.carousel) options_close();
        return;
    }
    int saved = settings_save_finished();
    unsigned pressed = held & ~settings.buttons;
    settings.buttons = held;
    if (!(pressed & (UP | DOWN | CANCEL | CONFIRM))) {
        if (saved) settings_render(amx, offset, buffer);
        return;
    }
    if (pressed & CANCEL) {
        if (settings.page == SETTINGS_PS1_DISCS) {
            settings.page = SETTINGS_PS1_CARD;
            settings.cursor = PS1_DISC_ASSIGNMENT_ROW;
            settings.status = 0;
            settings_render(amx, offset, buffer);
            return;
        }
        if (settings.page == SETTINGS_MAIN || settings.page == SETTINGS_UNAVAILABLE || settings.page == SETTINGS_PS1_CARD || settings.page == SETTINGS_LAUNCH_DISC) {
            settings_close(amx, held, offset, buffer);
            return;
        }
        settings.cursor = settings.page == SETTINGS_LOGO ? SETTINGS_LOGO_ROW :
                          settings.page == SETTINGS_CARD ? 3 : settings.page-SETTINGS_CORE;
        settings.page = SETTINGS_MAIN;
    } else if (pressed & (UP | DOWN)) {
        int next = settings.cursor + ((pressed & DOWN) != 0) - ((pressed & UP) != 0);
        if (next >= 0 && next < settings_row_count()) settings.cursor = next;
    } else if (settings.page == SETTINGS_LAUNCH_DISC) {
        if (!collection_boot_disc(amx,options.url,settings.cursor+1)) settings.status = "Could not launch selected disc";
    } else if (settings.page == SETTINGS_PS1_DISCS) {
        settings_set_confirm();
    } else if (settings.page == SETTINGS_PS1_CARD && settings.cursor == PS1_DISC_ASSIGNMENT_ROW) {
        settings.page = SETTINGS_PS1_DISCS;
        settings_set_list(0);
        settings.cursor = disc_choice.active ? 1 : 0;
    } else if (settings.page == SETTINGS_PS1_CARD) {
        char path[SETTINGS_PATH_BYTES];
        if (settings.cursor == NX_PS1_USE_PHYSICAL && !settings.ps1_physical_available) return;
        settings_ps1_choice_path(settings.path, path);
        if (settings_save_ps1_choice(path, settings.cursor)) {
            settings.ps1_choice = settings.cursor;
            settings.stock_page = SETTINGS_CLOSED;
            settings.status = 0;
        } else settings.status = "Could not save memory card choice";
    } else if (settings.page != SETTINGS_UNAVAILABLE) {
        struct game_preferences updated = settings.value;
        int i = settings.cursor;
        int opl = settings_uses_opl();
        settings.status = 0;
        if (settings.page == SETTINGS_MAIN && i < 3) {
            settings.page = SETTINGS_CORE+i;
            settings.cursor = i == 0 ? settings.value.core : i == 1 ? (opl ? settings.value.opl_display : settings.value.display) : 0;
            settings_render(amx, offset, buffer);
            return;
        }
        if (settings.page == SETTINGS_MAIN && settings.opl_available && i == 3) {
            settings.page = SETTINGS_CARD;
            settings.cursor = settings.value.card;
            settings_render(amx, offset, buffer);
            return;
        }
        if (settings.page == SETTINGS_MAIN && settings.opl_available && i == SETTINGS_LOGO_ROW) {
            settings.page = SETTINGS_LOGO;
            settings.cursor = settings.value.logo;
            settings_render(amx, offset, buffer);
            return;
        }
        if (settings_write.pid) {
            settings.status = "Another game's settings are saving";
            settings_render(amx, offset, buffer);
            return;
        }
        switch (settings.page) {
        case SETTINGS_MAIN:
            if (settings.opl_available && i == 4) updated.disable_return ^= 1;
            else updated = (struct game_preferences){0};
            break;
        case SETTINGS_CORE:
            if (i == SETTINGS_CORE_OPL && !settings.opl_available) {
                settings.status = "OPL is unavailable";
                settings_render(amx, offset, buffer);
                return;
            }
            updated.core = i;
            break;
        case SETTINGS_DISPLAY:
            if (opl) updated.opl_display = i;
            else updated.display = i;
            break;
        case SETTINGS_COMPAT:
            if (opl) {
                unsigned bit = i ? opl_modes[i-1].bit : 0;
                if (bit == NX_RETURN_DISABLE) updated.disable_return ^= 1;
                else updated.opl_compatibility = i ? updated.opl_compatibility ^ bit : 0;
            } else {
                updated.compatibility = i ? updated.compatibility ^ settings_modes[i-1].bit : 0;
            }
            break;
        case SETTINGS_CARD:
            updated.card = i;
            break;
        case SETTINGS_LOGO:
            updated.logo = i;
            break;
        }
        if (!updated.disable_return &&
            settings_effective_core(updated.core, settings.default_core, settings.opl_available) == SETTINGS_CORE_NEUTRINO &&
            (updated.compatibility & 8)) {
            settings.status = "Disable In-game Return for Unhook";
            settings_render(amx, offset, buffer);
            return;
        }
        int result = settings_start_save(settings.path, updated, settings.value,
                                         settings.default_core, settings.default_card);
        if (result == SETTINGS_SAVE_DONE) {
            settings.value = updated;
            settings.stock_page = SETTINGS_CLOSED;
        }
        else if (result == SETTINGS_SAVE_PENDING) settings.save_pending = 1;
        else settings.status = "Could not save settings";
    }
    settings_render(amx, offset, buffer);
}

static void settings_popup_item(void *amx, const int *args, int received)
{
    if (next_instruction(amx) != 0x3d10 || !find_script(amx, 2788, 89048) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner) return;
    int owner = self(amx);
    int stock = settings.stock_root && owner == settings.stock_root;
    if (!stock && (!settings.popup || owner != settings.popup)) return;
    int *item = stock ? &settings.stock_item : &settings.option_item;
    *item = 0;
    if (!received) return;
    int *message = address(amx, args[1]);
    int *sender = address(amx, args[2]);
    int *row = address(amx, args[4]);
    int menu = stock ? settings.stock_menu : settings.menu;
    int count = stock ? settings_row_count() : OPTION_COUNT;
    if (!count) count = 1; /* The unavailable page renders a Back row. */
    if (menu && message && *message == option("ITEM") && sender && *sender == menu &&
        row && *row >= 0 && *row < count)
        *item = *row + 1;
}

static void settings_popup_attach(void *amx, const int *args)
{
    int list = options.phase == OPT_OEM;
    if ((!list && view.phase != COLLECTION) || !view.library_page || !view.script ||
        args[0] != 16 || !find_script(amx, 2788, 89048) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner) return;
    int owner = self(amx);
    if (args[2] == 1132 && args[3] == 1144 && next_instruction(amx) == 0x5a3c) {
        /* The signed controller requests ITEM by index and can recreate any
         * row. Attachment order is independent of the visible order. */
        if (settings.stock_root && owner == settings.stock_root && settings.stock_item) {
            settings.stock_rows[settings.stock_item - 1] = args[1];
            settings.stock_item = 0;
        } else if (settings.popup && owner == settings.popup && settings.option_item) {
            settings.option_rows[settings.option_item - 1] = args[1];
            settings.option_item = 0;
        }
        return;
    }
    if (settings.stock_root && owner == settings.stock_root && args[2] == 408 && args[3] == 424) {
        settings.stock_menu = args[1];
        return;
    }
    if (settings.page) return;
    if (amx == view.script && args[2] == 864) {
        if (list && args[1] != options.popup) return;
        settings.menu = settings.popup = settings.release = settings.cancel = 0;
        settings.option_direction = 0;
        settings.option_item = settings.option_accent = 0;
        settings.navigator_option = 0;
        for (int row = 0; row < OPTION_COUNT; ++row) settings.option_rows[row] = 0;
        if (options_contains(amx, args[4], "optmenu1")) settings.row = 3;
        else if (options_contains(amx, args[4], "optmenu2")) settings.row = 1;
        else if (options_contains(amx, args[4], "optmenu4")) settings.row = 4;
        else return;
        settings.popup = args[1];
        settings.disc_count = 0;
        settings.read_only = settings.row == 1;
        if (view.ordered_options) {
            settings.option_accent = menu_read_accent();
            settings.row = OPTION_SETTINGS;
            settings.favorite = -1;
            int offset, *buffer;
            if (begin_scratch(amx, TITLE_CELLS, &offset, &buffer)) {
                if (list ? options_identity(offset, buffer) : options_bind(view.catalog_count, offset, buffer)) {
                    settings.favorite = favorite_status(options.url);
                    settings.disc_count = settings_group_count();
                }
                if(settings_library_record(options.url))settings.read_only=1;
                end_scratch(amx, offset);
            }
        }
        if (list) settings.release = 1;
    } else if (settings.popup && owner == settings.popup && args[2] == 408 && args[3] == 424) {
        settings.menu = args[1];
        if (list && settings.popup == options.popup) options_focus(view.script, 1);
    }
}

static void settings_vertical_step(void *amx, int *level, int *edge, unsigned direction,
                                   unsigned *previous)
{
    const unsigned directions = UP | DOWN | LEFT | RIGHT;
    unsigned step = direction == (UP | DOWN) ? 0 : direction & ~*previous;
    *previous = direction;
    /* general_menu's held-repeat countdown also gates fresh presses. */
    if (step && next_instruction(amx) == 0x41f0) {
        int *repeat = address(amx, 596);
        if (repeat) *repeat = 0;
    }
    if (level) *level = (*level & ~directions) | step;
    if (edge) *edge = (*edge & ~directions) | step;
}

static int settings_popup_pad(void *amx, const int *args)
{
    int list = options.phase == OPT_OEM;
    if ((!list && view.phase != COLLECTION) || !view.library_page || !settings.menu ||
        (list && settings.popup != options.popup) || !find_script(amx, 1036, 27340) ||
        native(SCENE, amx, (int[]){4, 0}) != view.owner || !valid(view.script, settings.popup)) return 0;
    int owner = self(amx);
    int *level = address(amx, args[1]), *edge = address(amx, args[2]);
    unsigned held = level ? (unsigned)*level : 0;
    unsigned direction = held & (UP | DOWN);
    if (settings.page && settings.stock_menu && owner == settings.stock_menu) {
        int count = settings_row_count();
        int focus = settings.stock_focus;
        /* Follow the committed signed cursor. Its ordinary row messages still
         * target the Options glow, which stays hidden until Settings closes. */
        if (valid(amx, focus)) {
            int row = native(GET_PUBVAR, view.script, (int[]){8, owner, SELECT_NAME});
            if (row >= 0 && row < (count ? count : 1) &&
                settings.stock_rows[row] != settings.stock_focus_target &&
                valid(amx, settings.stock_rows[row])) {
                settings.stock_focus_target = settings.stock_rows[row];
                settings.stock_focus_pending = 1;
                selector_bind(view.script, focus, settings.stock_focus_target);
            }
        }
        /* The signed PadState loop repeats from held levels. Feed it a single
         * Up/Down pulse while retaining its selection, sound and row motion. */
        settings_vertical_step(amx, level, edge, direction, &settings.stock_direction);
        if (settings.stock_release) {
            if (!(held & (CANCEL | CONFIRM))) settings.stock_release = 0;
        } else if (!settings.pending_button && edge && (*edge & (CANCEL | CONFIRM))) {
            int row = native(GET_PUBVAR, view.script, (int[]){8, owner, SELECT_NAME});
            if ((*edge & CANCEL) || settings.page == SETTINGS_UNAVAILABLE) settings.pending_button = CANCEL;
            else if (row >= 0 && row < settings_row_count()) {
                settings.pending_row = row;
                settings.pending_button = CONFIRM;
            }
        } else if (!settings.pending_button) {
            return 0;
        }
        options_zero_pad(amx, args);
        return 1;
    }
    if (owner != settings.menu) return 0;
    if (settings.cancel) {
        options_zero_pad(amx, args);
        if (!(held & CONFIRM) && level && edge) {
            settings.cancel = 0;
            *level = *edge = CANCEL;
        }
        return 1;
    }
    if (settings.page) {
        /* The signed Options dialog owns the pad while the main Collection
         * script waits for its reply. Consume the modal's poll before hiding
         * it from the underlying Options controller. */
        int stock = settings_stock_enabled();
        int cancel_before_menu = !settings.stock_menu && edge && (*edge & CANCEL);
        int save_ready = settings.save_pending && !settings_write.pid;
        int offset, *buffer;
        if ((!stock || settings.pending_button || cancel_before_menu || save_ready) &&
            begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
            if (!stock) {
                settings_frame(view.script, held, offset, buffer);
            } else if (settings.pending_button) {
                unsigned button = settings.pending_button;
                settings.pending_button = 0;
                if (button == CONFIRM) settings.cursor = settings.pending_row;
                settings.buttons = 0;
                settings_frame(view.script, button, offset, buffer);
            } else if (cancel_before_menu) {
                settings_close(view.script, held, offset, buffer);
            } else if (settings_save_finished()) {
                settings_render(view.script, offset, buffer);
            }
            end_scratch(view.script, offset);
        }
        options_zero_pad(amx, args);
        return 1;
    }
    if (view.ordered_options && !options.dialog)
        settings_vertical_step(amx, level, edge, direction, &settings.option_direction);
    if (settings.release) {
        if (!(held & (CANCEL | CONFIRM | (list ? OPTIONS : 0)))) settings.release = 0;
        options_zero_pad(amx, args);
        return 1;
    }
    if (list && level && edge && (*edge & OPTIONS)) {
        options_zero_pad(amx, args);
        *level = *edge = CANCEL;
        return 1;
    }
    if (!edge || !(*edge & CONFIRM)) return 0;
    int row = native(GET_PUBVAR, view.script, (int[]){8, settings.menu, SELECT_NAME});
    if (list) {
        int offset, *buffer, same = 0;
        if (begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
            same = options_identity(offset, buffer);
            end_scratch(view.script, offset);
        }
        if (!same || row < 0 || row >= OPTION_COUNT ||
            (row >= OPTION_NAVIGATOR && options_unavailable(row) &&
             !(row == OPTION_NAVIGATOR && navigator_option_available()) &&
             !(row == OPTION_DELETE && settings.disc_count))) {
            settings.cancel = !same;
            options_zero_pad(amx, args);
            return 1;
        }
    }
    if (view.ordered_options && row == OPTION_DELETE && settings.disc_count) {
        int offset, *buffer;
        if (begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
            if (options_identity(offset, buffer))
                settings_open_panel(view.script,held,1,offset,buffer,1);
            end_scratch(view.script, offset);
        }
        options_zero_pad(amx, args);
        return 1;
    }
    if (view.ordered_options && row == OPTION_NAVIGATOR && settings.navigator_option) {
        int offset, *buffer;
        if (navigator_option_available() && begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
            int changed = options_identity(offset, buffer) ? navigator_game_toggle(view.script, options.url, options.title) : -2;
            if (changed >= 0) {
                settings.cancel = 1;
                if (list) {
                    options.cursor = OPTION_NAVIGATOR;
                    options.reopen = 1;
                }
            } else if (settings_open(view.script, held, 1, offset, buffer)) {
                settings.page = SETTINGS_UNAVAILABLE;
                settings.status = changed == -1 ? "Navigator Menu is full" : "Could not save the shortcut";
                native(SET_SYSTEM, view.script, (int[]){8, 500, 2});
                settings_render(view.script, offset, buffer);
            }
            end_scratch(view.script, offset);
        }
        options_zero_pad(amx, args);
        return 1;
    }
    if (view.ordered_options && row == OPTION_FAVORITE) {
        int offset, *buffer;
        if (begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
            int marked = options_identity(offset, buffer) ? favorite_toggle(options.url) : -1;
            if (marked >= 0) {
                settings.cancel = 1;
                if (rail.favorites && !marked) rail.rebuild = 1;
                else if (list) {
                    options.cursor = OPTION_FAVORITE;
                    options.reopen = 1;
                }
            } else if (settings_open(view.script, held, 1, offset, buffer)) {
                settings.page = SETTINGS_UNAVAILABLE;
                settings.status = "Could not save Favorites";
                native(SET_SYSTEM, view.script, (int[]){8, 500, 2});
                settings_render(view.script, offset, buffer);
            }
            end_scratch(view.script, offset);
        }
        options_zero_pad(amx, args);
        return 1;
    }
    if (view.ordered_options && settings.read_only && row >= OPTION_NAVIGATOR) {
        options_zero_pad(amx, args);
        return 1;
    }
    if (row != settings.row) return 0;
    int offset, *buffer;
    if (begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
        if (list ? options_identity(offset, buffer) : options_bind(view.catalog_count, offset, buffer))
            settings_open(view.script, held, 1, offset, buffer);
        end_scratch(view.script, offset);
    }
    options_zero_pad(amx, args); /* No signed action exists for this last row. */
    return 1;
}
