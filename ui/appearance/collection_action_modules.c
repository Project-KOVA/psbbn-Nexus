/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Local Collection action files, loaded through the stock signed-script APIs. */
#include <stdint.h>

enum {
    GET_FILE_URI = 0x480d48, GET_FILE_IMAGE = 0x480cc8, SET_WINDOW_CALLBACK = 0x483ec0,
    LOAD_FILE = 0x5a4b80, VERIFY_IMAGE = 0x5c6420, VALID_AMX = 0x535070,
    LOAD_MODULE = 0x5350f0, RELEASE_MODULE = 0x535370, STRING_REPLACE = 0x913228,
    WINDOW_MODE = 0, WINDOW_VERSION = 1, WINDOW_URI = 3, WINDOW_KEY = 5,
    ON_DESTROY = 1, WINDOW_SLOTS = 2,
};

extern int guest_call(uint32_t entry, void *a0, uintptr_t a1, uintptr_t a2, uintptr_t a3);
extern int guest_call5(uint32_t entry, uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4);
extern void collection_free_file(void *file);

static const struct {
    const char *alias, *uri;
    unsigned signed_bytes, payload_bytes;
} action_modules[] = {
    {"game_dialog", "file:/opt0/bn/script/game/game_dialog.bnx", 5624, 5267},
    {"window", "file:/opt0/bn/script/parts/window.bnx", 2328, 1969},
    {"confirm_yesno", "file:/opt0/bn/script/parts/confirm_yesno.bnx", 6408, 6049},
    {"progress_window", "file:/opt0/bn/script/game/progress_window.bnx", 4784, 4425},
    {"progress_bar", "file:/opt0/bn/script/parts/progress_bar.bnx", 3312, 2956},
};

enum { ACTION_MODULE_COUNT = sizeof(action_modules) / sizeof(action_modules[0]) };
static struct {
    const uint32_t *window;
    void *images[ACTION_MODULE_COUNT];
} action_cache[WINDOW_SLOTS];

static int same_string(const char *actual, const char *expected)
{
    if (!actual) return 0;
    while (*actual == *expected) {
        if (!*expected) return 1;
        ++actual;
        ++expected;
    }
    return 0;
}

static int action_index(const char *alias)
{
    for (int i = 0; i < ACTION_MODULE_COUNT; ++i)
        if (same_string(alias, action_modules[i].alias)) return i;
    return -1;
}

static void release_action_window(unsigned slot)
{
    for (int i = 0; i < ACTION_MODULE_COUNT; ++i) {
        void *image = action_cache[slot].images[i];
        if (image) {
            action_cache[slot].images[i] = 0;
            guest_call(RELEASE_MODULE, image, 0, 0, 0);
            collection_free_file(image);
        }
    }
    action_cache[slot].window = 0;
}

static void release_first_action_window(void) { release_action_window(0); }
static void release_second_action_window(void) { release_action_window(1); }

static int action_window_slot(const uint32_t *window)
{
    int available = -1;
    for (int i = 0; i < WINDOW_SLOTS; ++i) {
        if (action_cache[i].window == window) return i;
        if (!action_cache[i].window) available = i;
    }
    return available;
}

static int load_action_module(uint32_t *window, int index)
{
    int slot = action_window_slot(window);
    if (slot < 0) return 0;
    if (action_cache[slot].images[index]) return 1;

    /* These are the original SceneWindow strings. Use its actual local
     * signing context and the same verification routine as thXmlLoader. */
    const char *key = (const void *)(uintptr_t)window[WINDOW_KEY];
    if (!key) return 0;
    uint32_t key_size = ((const uint32_t *)key)[-4];
    if (!key_size || key_size > 32) return 0;
    unsigned signed_size = 0, payload_size = 0;
    void *image = (void *)(uintptr_t)(uint32_t)guest_call(LOAD_FILE,
        (void *)(action_modules[index].uri + 5), (uintptr_t)&signed_size, 0, 0);
    if (!image) return 0;
    if (signed_size != action_modules[index].signed_bytes ||
        guest_call5(VERIFY_IMAGE, signed_size, (uintptr_t)image, key_size,
                    (uintptr_t)key, (uintptr_t)&payload_size) ||
        payload_size != action_modules[index].payload_bytes ||
        *(const uint32_t *)image != payload_size ||
        !guest_call(VALID_AMX, image, window[WINDOW_VERSION], 0, 0)) {
        collection_free_file(image);
        return 0;
    }

    if (!action_cache[slot].window) {
        void (*release)(void) = slot == 0 ? release_first_action_window : release_second_action_window;
        guest_call(SET_WINDOW_CALLBACK, window, ON_DESTROY, 0x584e4143u, (uintptr_t)release);
        action_cache[slot].window = window;
    }
    guest_call(LOAD_MODULE, image, 0, 0, 0);
    action_cache[slot].images[index] = image;
    return 1;
}

/* GCC 2.95 emits a hidden return-object argument for GetFileURI. The
 * replacement mutates that stock string using its own replace method. */
void *collection_action_uri(char **result, uint32_t *window, const char *const *file)
{
    guest_call(GET_FILE_URI, result, (uintptr_t)window, (uintptr_t)file, 0);
    if (**result || window[WINDOW_MODE] != 0 || window[WINDOW_VERSION] != 110 ||
        !same_string((const void *)(uintptr_t)window[WINDOW_URI], "file:/opt0/bn/script/game/game.xml"))
        return result;
    int index = action_index(*file);
    if (index >= 0 && load_action_module(window, index)) {
        const char *uri = action_modules[index].uri;
        const char *end = uri;
        while (*end) ++end;
        guest_call5(STRING_REPLACE, (uintptr_t)result, 0, 0, (uintptr_t)uri, end - uri);
    }
    return result;
}

void *collection_action_image(const uint32_t *window, const char *const *file)
{
    void *image = (void *)(uintptr_t)(uint32_t)guest_call(GET_FILE_IMAGE,
        (void *)window, (uintptr_t)file, 0, 0);
    if (image) return image;
    for (int slot = 0; slot < WINDOW_SLOTS; ++slot) {
        if (action_cache[slot].window != window) continue;
        int index = action_index(*file);
        return index >= 0 ? action_cache[slot].images[index] : 0;
    }
    return 0;
}
