/* Navigator displays one page at a time and keeps Nexus game records on the HDD. */
#ifndef NEXUS_NAVIGATOR_SHUTDOWN
#define NEXUS_NAVIGATOR_SHUTDOWN 0
#endif
#if NEXUS_NAVIGATOR_SHUTDOWN
#include "navigator_shutdown.inc"
#endif

enum { SHORTCUT_GET = 0x50d9d8, SHORTCUT_DEL = 0x50df88, SHORTCUT_NUM = 0x50e330,
       MSGBOX_START = 0x509ae0, NAVIGATOR_OPEN = 0x4b5610, NAVIGATOR_PINS = 32,
       NAVIGATOR_ROWS = 7, NAVIGATOR_PAGE_PINS = NAVIGATOR_ROWS - 2 - NEXUS_NAVIGATOR_SHUTDOWN };
static const char navigator_game_link[] = "file:/opt0/bn/script/nexus-game-shortcut.xml";
static const char navigator_page_link[] = "file:/opt0/bn/script/nexus-shortcut-page.xml";
static const char navigator_store[] = "/opt0/bn/nexus/game-settings/navigator-shortcuts";

struct navigator_pin { char key[32], label[128]; };
static struct navigator_pin navigator_page_pins[NAVIGATOR_ROWS];
static struct {
    void *script;
    int scene, total, stock, page, start, count, previous, next;
    int requested;
    unsigned reopen_until;
} navigator;

static int navigator_game_key(const int *uri, char key[FAVORITE_URI_BYTES])
{
    return NEXUS_LIBRARY_PREVIEW && favorites_uri(uri, key) && library_selected(key);
}

static int navigator_game_supported(const int *uri)
{
    char key[FAVORITE_URI_BYTES];
    return navigator_game_key(uri, key);
}

static int navigator_load(struct navigator_pin *pins)
{
    int size = read_title_state(navigator_store, (unsigned char *)pins, (NAVIGATOR_PINS + 1) * sizeof(*pins));
    if (size < 0 || size % sizeof(*pins) || (unsigned)size > NAVIGATOR_PINS * sizeof(*pins)) return -1;
    int count = size / sizeof(*pins);
    for (int i = 0; i < count; ++i) {
        const struct navigator_pin *pin = &pins[i];
        if (pin->key[sizeof(pin->key) - 1] || pin->label[sizeof(pin->label) - 1] ||
            !library_selected(pin->key) || !pin->label[0]) return -1;
    }
    return count;
}

static int navigator_find(const struct navigator_pin *pins, const char *key, int count)
{
    for (int i = 0; i < count; ++i) {
        unsigned n = 0;
        while (key[n] && key[n] == pins[i].key[n]) ++n;
        if (!key[n] && !pins[i].key[n]) return i;
    }
    return -1;
}

static int navigator_game_index(void *amx, const int *uri)
{
    (void)amx;
    char key[FAVORITE_URI_BYTES];
    if (!navigator_game_key(uri, key)) return -2;
    struct navigator_pin pins[NAVIGATOR_PINS + 1];
    int count = navigator_load(pins);
    return count < 0 ? -2 : navigator_find(pins, key, count);
}

static int navigator_save(const struct navigator_pin *pins, int count)
{
    if (!count) {
        int result = collection_settings_syscall(4010, (uintptr_t)navigator_store, 0, 0);
        return result == 0 || result == -2;
    }
    return save_title_state(navigator_store, pins, count * sizeof(*pins));
}

static int navigator_remove(struct navigator_pin *pins, int index, int count)
{
    for (int i = index; i + 1 < count; ++i) pins[i] = pins[i + 1];
    return navigator_save(pins, count - 1);
}

static int navigator_game_toggle(void *amx, const int *uri, const int *title)
{
    (void)amx;
    char key[FAVORITE_URI_BYTES];
    if (!navigator_game_key(uri, key) || !title[0]) return -2;
    struct navigator_pin pins[NAVIGATOR_PINS + 1];
    int count = navigator_load(pins);
    if (count < 0) return -2;
    int index = navigator_find(pins, key, count);
    if (index >= 0) return navigator_remove(pins, index, count) ? 0 : -2;
    if (count == NAVIGATOR_PINS) return -1;
    struct navigator_pin *pin = &pins[count];
    for (unsigned i = 0; i < sizeof(*pin); ++i) ((unsigned char *)pin)[i] = 0;
    for (unsigned i = 0; key[i]; ++i) pin->key[i] = key[i];
    unsigned end = 0;
    while (end + 1 < sizeof(pin->label) && title[end]) ++end;
    /* The signed Navigator uses semicolon-delimited arguments and UTF-8 labels. */
    while (end && (title[end] & 0xc0) == 0x80) --end;
    for (unsigned i = 0; i < end; ++i) {
        unsigned char byte = title[i];
        pin->label[i] = byte == ';' ? ',' : byte < 32 ? ' ' : byte;
    }
    return navigator_save(pins, count + 1) ? 1 : -2;
}

static int navigator_script(void *amx)
{
    return NEXUS_LIBRARY_PREVIEW && find_script(amx, 1516, 25076);
}

static void navigator_layout(const struct navigator_pin *pins, int count)
{
    navigator.total = count < 0 ? 0 : count;
    int first = NAVIGATOR_ROWS - navigator.stock - NEXUS_NAVIGATOR_SHUTDOWN;
    if (navigator.total > first) --first;
    int remaining = navigator.total - first;
    if (remaining <= 0) navigator.page = 0;
    else if (navigator.page > (remaining + NAVIGATOR_PAGE_PINS - 1) / NAVIGATOR_PAGE_PINS)
        navigator.page = (remaining + NAVIGATOR_PAGE_PINS - 1) / NAVIGATOR_PAGE_PINS;
    navigator.start = navigator.page ? first + (navigator.page - 1) * NAVIGATOR_PAGE_PINS : 0;
    int capacity = navigator.page ? NAVIGATOR_PAGE_PINS : first;
    navigator.count = navigator.total - navigator.start;
    if (navigator.count > capacity) navigator.count = capacity;
    navigator.previous = navigator.page > 0;
    navigator.next = navigator.start + navigator.count < navigator.total;
    for (int i = 0; i < navigator.count; ++i) navigator_page_pins[i] = pins[navigator.start + i];
}

static void navigator_read_page(void)
{
    struct navigator_pin pins[NAVIGATOR_PINS + 1];
    navigator_layout(pins, navigator_load(pins));
}

int collection_navigator_count(void *amx, const int *args)
{
    int stock = native(SHORTCUT_NUM, amx, args);
    if (args[0] != 4 || args[1] || stock < 0 || stock > 4 || !navigator_script(amx)) return stock;
    int scene = native(SCENE, amx, (int[]){4, 0});
    int fresh = navigator.script != amx || navigator.scene != scene;
    if (fresh) {
        navigator.script = amx;
        navigator.scene = scene;
        navigator.page = navigator.requested;
        navigator.requested = 0;
    }
    if (fresh || navigator.stock != stock) {
        navigator.stock = stock;
        navigator_read_page();
    }
    return (navigator.page ? 0 : stock) + navigator.count + navigator.previous + navigator.next + NEXUS_NAVIGATOR_SHUTDOWN;
}

int collection_navigator_get(void *amx, const int *args)
{
    if (args[0] != 20 || args[1] || args[2] < 0 || (unsigned)args[3] > 2 ||
        args[5] <= 0 || !navigator_script(amx) || navigator.script != amx)
        return native(SHORTCUT_GET, amx, args);

    int row = args[2] - (navigator.page ? 0 : navigator.stock);
    if (row < 0) return native(SHORTCUT_GET, amx, args);
    const char *field;
    if (row < navigator.count) {
        const struct navigator_pin *pin = &navigator_page_pins[row];
        field = args[3] == 0 ? pin->label : args[3] == 1 ? navigator_game_link : pin->key;
    } else if (row < navigator.count + navigator.previous + navigator.next) {
        int previous = navigator.previous && row == navigator.count;
        field = args[3] == 0 ? (previous ? "Previous page" : "Next page") :
                args[3] == 1 ? navigator_page_link : (previous ? "-" : "+");
#if NEXUS_NAVIGATOR_SHUTDOWN
    } else if (row == navigator.count + navigator.previous + navigator.next) {
        field = args[3] == 0 ? "Shut Down" : args[3] == 1 ? navigator_shutdown_link : navigator_shutdown_action;
#endif
    } else {
        return native(SHORTCUT_GET, amx, args);
    }
    int *buffer = address(amx, args[4]);
    if (buffer) {
        unsigned n = 0, limit = 4 * (unsigned)args[5] - 1;
        while (*field && n < limit) packed_byte(buffer, &n, *field++);
        packed_byte(buffer, &n, 0);
    }
    return 0;
}

int collection_navigator_remove(void *amx, const int *args)
{
    if (args[0] != 12 || args[1] || !navigator_script(amx))
        return native(SHORTCUT_DEL, amx, args);
#if NEXUS_NAVIGATOR_SHUTDOWN
    if (entry_file(amx, args[2], navigator_shutdown_link)) return 0;
#endif
    if (entry_file(amx, args[2], navigator_page_link)) return 0;
    if (!entry_file(amx, args[2], navigator_game_link)) return native(SHORTCUT_DEL, amx, args);
    char key[FAVORITE_URI_BYTES];
    if (!library_cells(amx, args[3], key, sizeof(key))) return 0;
    struct navigator_pin pins[NAVIGATOR_PINS + 1];
    int count = navigator_load(pins);
    int index = navigator_find(pins, key, count);
    if (index >= 0 && navigator_remove(pins, index, count)) navigator_layout(pins, count - 1);
    return 0;
}

static void navigator_reopen(void)
{
    if (!navigator.reopen_until) return;
    if ((int)(collection_ticks() - navigator.reopen_until) >= 0) {
        navigator.requested = navigator.reopen_until = 0;
    } else {
        unsigned deadline = navigator.reopen_until;
        navigator.reopen_until = 0;
        if (!guest_call(NAVIGATOR_OPEN, 0, 0, 0, 0)) navigator.reopen_until = deadline;
    }
}

static int navigator_boot_runtime(void *amx, const char *runtime, int platform)
{
    enum { BOOT_KEY = 0x4d0b38, BOOT_INIT = 0x4d0c10 };
    static const char base64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char rotated[] = "NOPQRSTUVWXYZABCDEFGHIJKLMnopqrstuvwxyzabcdefghijklm0123456789+/";
    if (!runtime) return 0;

    /* Same hdd0 application and per-record handoff token as Collection X. */
    const char *const fields[] = {"BootHddApp", platform == 'P' ?
        "hdd0:PP.NEXUS.PSX:PATINFO" : "hdd0:PP.NEXUS.RUNTIME:PATINFO", library_launch.token};
    unsigned char encrypted[184];
    int offset, *buffer;
    if (!begin_scratch(amx, 253, &offset, &buffer)) return 0;
    literal(buffer, runtime);
    buffer[64] = buffer[128] = 0;
    if (native(SONIC_BOOT_PATH, amx, (int[]){12, offset, offset + 256, offset + 512}) != 2 ||
        !entry_file(amx, offset + 256, fields[1])) {
        end_scratch(amx, offset);
        return 0;
    }
    native(BOOT_KEY, amx, (int[]){4, offset});
    for (unsigned i = 0; i < 16; ++i) encrypted[i] = ((unsigned char *)buffer)[i];
    encode_boot_slot(buffer, encrypted, 16, base64);
    native(SONIC_SET_SLOT, amx, (int[]){8, 0, offset});
    native(BOOT_INIT, amx, (int[]){0});
    for (unsigned i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        int size = guest_call(SONIC_BOOT_DES, (void *)fields[i], (uintptr_t)encrypted, 0, 0);
        if (size <= 0 || size > (int)sizeof(encrypted) || size % 8) {
            end_scratch(amx, offset);
            return 0;
        }
        encode_boot_slot(buffer, encrypted, size, rotated);
        native(SONIC_SET_SLOT, amx, (int[]){8, i + 1, offset});
    }
    end_scratch(amx, offset);
    native(SONIC_COMMIT, amx, (int[]){4, 4});
    return 1;
}

static int navigator_boot_game(void *amx,const char *uri,int platform)
{
    return navigator_boot_runtime(amx,library_prepare_launch(uri,platform),platform);
}
static int navigator_game_link_selected(void *amx, const int *args)
{
    if (args[0] != 16 || args[4] != 2 || next_instruction(amx) != 0x2d68 || !navigator_script(amx))
        return 0;
#if NEXUS_NAVIGATOR_SHUTDOWN
    if (entry_file(amx, args[1], navigator_shutdown_link)) {
        if (navigator.script == amx && navigator.scene == native(SCENE, amx, (int[]){4, 0}) &&
            entry_file(amx, args[3], navigator_shutdown_action))
            navigator_shutdown_start();
        return 1;
    }
#endif
    if (entry_file(amx, args[1], navigator_page_link)) {
        int previous = entry_file(amx, args[3], "-");
        int next = entry_file(amx, args[3], "+");
        int scene = native(SCENE, amx, (int[]){4, 0});
        if (navigator.script == amx && navigator.scene == scene &&
            ((previous && navigator.previous) || (next && navigator.next))) {
            navigator.requested = navigator.page + (next ? 1 : -1);
            navigator.reopen_until = collection_ticks() + 1500;
            navigator.script = 0;
            native(DESTROY, amx, (int[]){4, scene});
        }
        return 1;
    }
    if (!entry_file(amx, args[1], navigator_game_link)) return 0;
    char uri[FAVORITE_URI_BYTES];
    settings_save_poll();
    int platform = library_cells(amx, args[3], uri, sizeof(uri)) ? library_selected(uri) : 0;
    if (platform && navigator_boot_game(amx, uri, platform)) return 1;

    int offset, *buffer;
    if (begin_scratch(amx, 68, &offset, &buffer)) {
        literal(buffer, "Game unavailable. Reconnect its drive or refresh the library.");
        literal(buffer + 64, "OK");
        buffer[67] = 0;
        native(MSGBOX_START, amx, (int[]){20, 1, offset, offset + 256, offset + 268, 0});
        end_scratch(amx, offset);
    }
    return 1;
}
