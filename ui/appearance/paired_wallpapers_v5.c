/* Saved Eclipse Cloud choices and the stock Customize row's availability. */
#define PAIRED_CLOUD_MENU
#define wallpaper_apply paired_apply_wallpaper
#include "paired_wallpapers_v4.c"
#undef wallpaper_apply

static const char cloud_settings_path[] = "/opt0/bn/nexus/appearance/state/eclipse-cloud";
static const char cloud_defaults[] = "011";
static char cloud_settings[4];

static const char *read_cloud_settings(void) {
    if (cloud_settings[0]) return cloud_settings;
    char saved[4] = {0};
    int count = wp_syscall(4085, cloud_settings_path, saved, sizeof(saved));
    const char *value = cloud_defaults;
    if (count == 3 && (unsigned)(saved[0] - '0') <= 2 &&
        (unsigned)(saved[1] - '0') <= 2 && (unsigned)(saved[2] - '0') <= 2)
        value = saved;
    for (unsigned i = 0; i < 3; ++i) cloud_settings[i] = value[i];
    return cloud_settings;
}

static EclipseCloudPreset eclipse_cloud_preset(void) {
    static const float tints[][3] = {{0.18f, 0.12f, 0.38f}, {0.10f, 0.26f, 0.42f},
                                    {0.26f, 0.30f, 0.36f}};
    static const float speeds[] = {0.0f, 0.25f, 1.0f};
    static const int densities[] = {0, 16, 32};
    const char *settings = read_cloud_settings();
    const float *tint = tints[settings[0] - '0'];
    return (EclipseCloudPreset){tint[0], tint[1], tint[2], speeds[settings[1] - '0'],
                               densities[settings[2] - '0']};
}

void wallpaper_apply(const char *uri) {
    static const char action[] = "/opt0/bn/script/nexus-cloud-";
    unsigned size = length(uri, 128);
    const char *path = uri;
    if (size >= 5 && equal(path, "file:", 5)) { path += 5; size -= 5; }
    unsigned prefix = sizeof(action) - 1;
    if (size < prefix || !equal(path, action, prefix)) {
        paired_apply_wallpaper(uri);
        return;
    }
    if (size != prefix + 6 || !equal(path + prefix + 2, ".xml", 4) || read_preference() != 3)
        return;

    char field = path[prefix], choice = path[prefix + 1];
    const char *current = read_cloud_settings();
    char next[] = {current[0], current[1], current[2], 0};
    if (field == 'r' && choice == '0') {
        for (unsigned i = 0; i < 3; ++i) next[i] = cloud_defaults[i];
    } else {
        if ((unsigned)(choice - '0') > 2) return;
        switch (field) {
        case 'c': next[0] = choice; break;
        case 'm': next[1] = choice; break;
        case 'd': next[2] = choice; break;
        default: return;
        }
    }
    if (equal(next, current, 3)) return;
    int result = publish_link(cloud_settings_path,
                              "/opt0/bn/nexus/appearance/state/.eclipse-cloud-00000000", next);
    if (!result) {
        for (unsigned i = 0; i < 3; ++i) cloud_settings[i] = next[i];
        wp_call(PAIR_RETIRE_BG, (void *)(uintptr_t)500, 0, 0, 0);
    }
}

static const unsigned *amx_cells(void *amx, int offset) {
    const unsigned *cells = 0;
    return wp_call(PAIR_AMX_GET_ADDR, amx, offset, (uintptr_t)&cells, 0) ? 0 : cells;
}

static int amx_string_is(const unsigned *cells, const char *expected) {
    if (!cells) return 0;
    int packed = cells[0] > 255;
    for (unsigned i = 0; ; ++i) {
        unsigned value = packed ? (cells[i / 4] >> (24 - (i % 4) * 8)) & 255 : cells[i];
        if (value != (unsigned char)expected[i]) return 0;
        if (!value) return 1;
    }
}

int paired_dom_get_data(void *amx, const int *args) {
    int result = call_native(PAIR_PRIOR_DOM_GET_DATA, amx, args);
    if (!result || args[0] != 16 || args[4] < 4 || args[4] > 128) return result;
    const unsigned char *program = (const void *)(uintptr_t)word(amx);
    if (word(program + 12) != 2644 || word(program + 16) != 64976) return result;
    const unsigned *value = amx_cells(amx, args[3]);
    const char *replacement = 0;
    if (amx_string_is(value, "disable") && read_preference() == 3 &&
        amx_string_is(amx_cells(amx, args[2]), "link")) {
        /* top_list's existing packed "id" argument. Reuse the native DOM
         * getter and its output cell buffer for the exact item check. */
        int id[] = {16, args[1], 500, args[3], args[4]};
        int found = call_native(PAIR_DOM_GET_DATA, amx, id);
        replacement = found && amx_string_is(value, "NEXUS-CLOUDS") ? "subgroup" : "disable";
    } else if (amx_string_is(value, "@cloud-color")) {
        static const char *const labels[] = {"Color: Blue-Violet", "Color: Ice Blue", "Color: Silver"};
        replacement = labels[read_cloud_settings()[0] - '0'];
    } else if (amx_string_is(value, "@cloud-motion")) {
        static const char *const labels[] = {"Motion: Still", "Motion: Slow", "Motion: Normal"};
        replacement = labels[read_cloud_settings()[1] - '0'];
    } else if (amx_string_is(value, "@cloud-density")) {
        static const char *const labels[] = {"Density: Off", "Density: Light", "Density: Full"};
        replacement = labels[read_cloud_settings()[2] - '0'];
    }
    if (replacement && length(replacement, (unsigned)args[4] * 4) < (unsigned)args[4] * 4)
        wp_call(PAIR_AMX_SET_STRING, (void *)value, (uintptr_t)replacement, 1, 0);
    return result;
}
