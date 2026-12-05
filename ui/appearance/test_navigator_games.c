#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NEXUS_LIBRARY_PREVIEW 1
#define NEXUS_NAVIGATOR_SHUTDOWN 1
enum { FAVORITE_URI_BYTES = 128, SONIC_BOOT_DES = 0x4949a8, SONIC_BOOT_PATH = 0x4ce888,
       SONIC_SET_SLOT = 0x4d0ee0, SONIC_COMMIT = 0x4d1048, SCENE = 1, DESTROY = 2 };
static struct { char token[32]; } library_launch = {"NXL2|test"};
static const char key[] = "pfs:/PP.NEXUS.L000000000000000a";
static int cells[4096], pc, signed_navigator, entries, checked, available = 1;
static int writes, commits, dialogs, scratch, scene = 17, opened;
static unsigned char saved[6000];
static unsigned saved_bytes;
static unsigned ticks = 3000;
static int backend_ready = 1, modal, answer, shutdown_requests, stock_reboot;
enum { SETTINGS_SAVE_FAILED = -1 };
static struct { int pid, result; } settings_write;

static int *literal(int *output, const char *text)
{
    while (*text) *output++ = (unsigned char)*text++;
    *output = 0;
    return output;
}

static int favorites_uri(const int *input, char *output)
{
    for (int i = 0; i < FAVORITE_URI_BYTES; ++i)
        if (!(output[i] = input[i])) return i > 0;
    return 0;
}

static int library_selected(const char *uri)
{
    const char *digits = "0123456789abcdef";
    unsigned stem = sizeof(key) - 3;
    return strlen(uri) == sizeof(key) - 1 && !strncmp(uri, key, stem) &&
        strchr(digits, uri[stem]) && strchr(digits, uri[stem + 1]) ? 'L' : 0;
}
static void settings_save_poll(void) {}
static void navigator_request_dashboard_exit(void) { ++shutdown_requests; }
static unsigned next_instruction(void *amx) { (void)amx; return pc; }
static int find_script(void *amx, unsigned code, unsigned data)
{ (void)amx; return signed_navigator && code == 1516 && data == 25076; }
static unsigned collection_ticks(void) { return ticks; }
static int *address(void *amx, int offset) { (void)amx; return cells + offset / 4; }

static int begin_scratch(void *amx, int count, int *offset, int **buffer)
{
    (void)amx;
    assert(!scratch && count < 2048);
    scratch = 1;
    *offset = 4096;
    *buffer = cells + 1024;
    return 1;
}

static void end_scratch(void *amx, int offset)
{ (void)amx; assert(offset == 4096 && scratch); scratch = 0; }

static void packed_byte(int *buffer, unsigned *size, unsigned char byte)
{
    unsigned shift = 24 - 8 * (*size % 4);
    if (shift == 24) buffer[*size / 4] = 0;
    buffer[*size / 4] |= (uint32_t)byte << shift;
    ++*size;
}

static int library_cells(void *amx, int offset, char *out, unsigned capacity)
{
    (void)amx;
    int *input = cells + offset / 4;
    int packed = (unsigned)*input > 255;
    for (unsigned i = 0; i < capacity; ++i) {
        out[i] = packed ? (int)((unsigned)input[i / 4] >> (24 - (i % 4) * 8)) : input[i];
        if (!out[i]) return 1;
    }
    return 0;
}

static int entry_file(void *amx, int offset, const char *text)
{
    char out[128];
    return library_cells(amx, offset, out, sizeof(out)) && !strcmp(out, text);
}

static const char *library_prepare_launch(const char *uri, int platform)
{
    assert(platform == 'L' && !strcmp(uri, key));
    ++checked;
    return available ? "pfs:/PP.NEXUS.RUNTIME" : 0;
}

static int read_title_state(const char *path, unsigned char *out, unsigned capacity)
{
    assert(strstr(path, "navigator-shortcuts") && capacity >= saved_bytes);
    memcpy(out, saved, saved_bytes);
    return saved_bytes;
}

static int save_title_state(const char *path, const void *data, unsigned size)
{
    assert(strstr(path, "navigator-shortcuts") && size <= sizeof(saved));
    memcpy(saved, data, size);
    saved_bytes = size;
    return 1;
}

static int collection_settings_syscall(int call, uintptr_t path, unsigned a, unsigned b)
{
    if (call == 4033) {
        assert((strstr((const char *)path, "nexus-poweroff") || strstr((const char *)path, "nexus-hdd-flush")) && a == 1 && !b);
        return backend_ready ? 0 : -2;
    }
    assert(call == 4010 && strstr((const char *)path, "navigator-shortcuts") && !a && !b);
    saved_bytes = 0;
    return 0;
}

static void encode_boot_slot(int *out, const unsigned char *data, unsigned size, const char *alphabet)
{ assert(data && size && !(size % 8) && strlen(alphabet) == 64); literal(out, "encoded"); }

static int native(uint32_t entry, void *amx, const int *args);
static int guest_call(uint32_t entry, void *text, uintptr_t out, uintptr_t unused, uintptr_t unused2);

#include "navigator_games.inc"

int guest_call5(uint32_t entry, uintptr_t type, uintptr_t message, uintptr_t yes, uintptr_t no, uintptr_t flag)
{
    assert(entry == MSGBOX_OPEN && !flag && !modal);
    if (type == 2) {
        assert(!strcmp((const char *)message, "Shut down the console?"));
        assert(!strcmp((const char *)yes, "Shut Down") && !strcmp((const char *)no, "Cancel"));
    } else if (type == 0) {
        assert(!strcmp((const char *)message, "Shutting down..."));
    } else {
        assert(type == 1 && !strcmp((const char *)yes, "OK"));
    }
    modal = (int)type + 1;
    return 1;
}

static int native(uint32_t entry, void *amx, const int *args)
{
    switch (entry) {
    case SHORTCUT_NUM: return entries;
    case SHORTCUT_GET:
        assert(args[2] < entries);
        literal(cells + args[4] / 4, "legacy");
        return 0;
    case SHORTCUT_DEL: return 0;
    case SCENE: return scene;
    case DESTROY: assert(args[1] == scene); ++scene; return 0;
    case SONIC_BOOT_PATH:
        assert(entry_file(amx, args[1], "pfs:/PP.NEXUS.RUNTIME"));
        literal(cells + args[2] / 4, "hdd0:PP.NEXUS.RUNTIME:PATINFO");
        return 2;
    case 0x4d0b38:
        memset(cells + args[1] / 4, 0x11, 16);
        return 0;
    case 0x4d0c10: return 0;
    case SONIC_SET_SLOT:
        assert(args[1] == writes && entry_file(amx, args[2], "encoded"));
        ++writes;
        return 0;
    case SONIC_COMMIT:
        assert(writes == 4 && args[1] == 4);
        ++commits;
        return 0;
    case MSGBOX_START:
        assert(entry_file(amx, args[2], "Game unavailable. Reconnect its drive or refresh the library."));
        assert(entry_file(amx, args[3], "OK") && !cells[args[4] / 4]);
        ++dialogs;
        return 0;
    default: assert(0); return 0;
    }
}

static int guest_call(uint32_t entry, void *text, uintptr_t out, uintptr_t unused, uintptr_t unused2)
{
    if (entry == NAVIGATOR_OPEN) { ++opened; return 1; }
    if (entry == 0x4d0050) { ++stock_reboot; return 0; }
    if (entry == MSGBOX_SYNC) {
        int result = answer;
        if (result) modal = answer = 0;
        return result;
    }
    const char *const fields[] = {"BootHddApp", "hdd0:PP.NEXUS.RUNTIME:PATINFO", library_launch.token};
    assert(entry == SONIC_BOOT_DES && writes >= 1 && writes <= 3 && !unused && !unused2);
    assert(!strcmp(text, fields[writes - 1]));
    memset((void *)out, 0x22, 8);
    return 8;
}

int main(void)
{
    int title[] = {'T', 'e', 's', 't', ';', ' ', 'G', 'a', 'm', 'e', 0};
    int uri[FAVORITE_URI_BYTES];
    literal(uri, key);
    assert(navigator_game_supported(uri));
    struct navigator_pin pins[NAVIGATOR_PINS + 1];
    assert(navigator_game_toggle(cells, uri, title) == 1 && navigator_load(pins) == 1);
    assert(!strcmp(pins[0].label, "Test, Game"));
    assert(navigator_game_index(cells, uri) == 0);
    assert(navigator_game_toggle(cells, uri, title) == 0 && !saved_bytes);
    char record[sizeof(key)];
    for (int i = 1; i <= NAVIGATOR_PINS + 1; ++i) {
        snprintf(record, sizeof(record), "%.*s%02x", (int)sizeof(key) - 3, key, i);
        literal(uri, record);
        assert(navigator_game_toggle(cells, uri, title) == (i <= NAVIGATOR_PINS ? 1 : -1));
    }
    entries = 4;
    literal(cells + 16, navigator_game_link);
    literal(cells + 96, key);
    int args[] = {16, 64, 0, 384, 2};
    pc = 0x2d68;
    assert(!navigator_game_link_selected(cells, args) && !checked);
    signed_navigator = 1;
    pc = 0x2908;
    assert(!navigator_game_link_selected(cells, args) && !checked);
    pc = 0x2d68;
    assert(navigator_game_link_selected(cells, args) && checked == 1 && commits == 1 && !dialogs);
    available = 0;
    assert(navigator_game_link_selected(cells, args) && checked == 2 && commits == 1 && dialogs == 1);
    literal(cells + 96, "pfs:/wrong-drive");
    assert(navigator_game_link_selected(cells, args) && checked == 2 && commits == 1 && dialogs == 2);
    assert(collection_navigator_count(cells, (int[]){4, 0}) == 7);
    collection_navigator_get(cells, (int[]){20, 0, 0, 0, 128, 64});
    assert(entry_file(cells, 128, "legacy"));
    collection_navigator_get(cells, (int[]){20, 0, 5, 1, 64, 64});
    collection_navigator_get(cells, (int[]){20, 0, 5, 2, 384, 64});
    assert(navigator_game_link_selected(cells, args) && !navigator.script);
    navigator_reopen();
    assert(opened == 1 && collection_navigator_count(cells, (int[]){4, 0}) == 7);
    assert(navigator.start == 1 && navigator.count == 4 && navigator.previous && navigator.next);
    collection_navigator_get(cells, (int[]){20, 0, 0, 1, 64, 64});
    collection_navigator_get(cells, (int[]){20, 0, 0, 2, 384, 64});
    assert(collection_navigator_remove(cells, (int[]){12, 0, 64, 384}) == 0);
    assert(navigator.total == NAVIGATOR_PINS - 1 && saved_bytes == (NAVIGATOR_PINS - 1) * sizeof(*pins));
    assert(navigator_load(pins) == NAVIGATOR_PINS - 1);
    pins[NAVIGATOR_PINS - 1] = pins[0];

    for (int stock = 0; stock <= 4; ++stock) {
        for (int total = 0; total <= NAVIGATOR_PINS; ++total) {
            int seen = 0;
            navigator.stock = stock;
            for (int page = 0; ; ++page) {
                navigator.page = page;
                navigator_layout(pins, total);
                assert(navigator.start == seen);
                seen += navigator.count;
                int last = (page ? 0 : stock) + navigator.count + navigator.previous + navigator.next;
                assert(last < NAVIGATOR_ROWS);
                collection_navigator_get(cells, (int[]){20, 0, last, 0, 128, 64});
                assert(entry_file(cells, 128, "Shut Down"));
                if (!navigator.next) break;
            }
            assert(seen == total);
        }
    }
    assert(navigator_finish_dashboard() == 0 && stock_reboot == 1);
    literal(cells + 16, navigator_shutdown_link);
    literal(cells + 96, navigator_shutdown_action);
    int page = navigator.page;
    int size = saved_bytes;
    assert(collection_navigator_remove(cells, (int[]){12, 0, 64, 384}) == 0 && saved_bytes == (unsigned)size);
    ++scene;
    assert(navigator_game_link_selected(cells, args) && !modal);
    --scene;
    backend_ready = 0;
    assert(navigator_game_link_selected(cells, args) && modal == 2 && shutdown_state.phase == SHUTDOWN_IDLE);
    backend_ready = 1;
    modal = 0;
    assert(navigator_game_link_selected(cells, args) && modal == 3);
    assert(navigator_game_link_selected(cells, args) && modal == 3);
    answer = 2;
    navigator_shutdown_poll();
    assert(!modal && !shutdown_requests && navigator.page == page);
    assert(navigator_game_link_selected(cells, args));
    answer = -1;
    navigator_shutdown_poll();
    assert(!modal && !shutdown_requests && navigator.page == page);

    settings_write.pid = 123;
    assert(navigator_game_link_selected(cells, args));
    answer = 1;
    navigator_shutdown_poll();
    assert(shutdown_state.phase == SHUTDOWN_DRAIN && !shutdown_requests);
    ticks += 300;
    navigator_shutdown_poll();
    assert(shutdown_state.phase == SHUTDOWN_IDLE && modal == 2 && !shutdown_requests);
    modal = 0;
    assert(navigator_game_link_selected(cells, args));
    answer = 1;
    navigator_shutdown_poll();
    settings_write.pid = 0;
    settings_write.result = SETTINGS_SAVE_FAILED;
    navigator_shutdown_poll();
    assert(shutdown_state.phase == SHUTDOWN_IDLE && modal == 2 && !shutdown_requests);

    modal = 0;
    settings_write.result = 0;
    assert(navigator_game_link_selected(cells, args));
    answer = 1;
    navigator_shutdown_poll();
    assert(shutdown_state.phase == SHUTDOWN_STATUS && modal == 1 && !shutdown_requests);
    ticks += 49;
    navigator_shutdown_poll();
    assert(!shutdown_requests);
    ++ticks;
    navigator_shutdown_poll();
    navigator_shutdown_poll();
    assert(shutdown_requests == 1 && navigator_finish_dashboard() == SHUTDOWN_EXIT_CODE && stock_reboot == 1);
    puts("Navigator paging, shortcut launch, Cancel/Circle, save drain and one-shot shutdown passed.");
}
