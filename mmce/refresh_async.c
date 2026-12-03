/* SPDX-License-Identifier: MIT
 * Signed top_list passes a writable URI buffer to xmlLoadStart. Dispatch
 * the card action before loading its real result page. No AMX heap needed.
 */
#define PAGE "file:/opt0/bn/script/card0.xml"
#define SCRIPT "/opt0/bn/nexus/library/refresh-all"
enum { CHECK_REQUEST = 7, REFRESHING = 6 };
typedef unsigned int cell;
typedef __UINTPTR_TYPE__ address;
extern int guest_call(unsigned, void *, address, address, address);
extern int collection_settings_syscall(unsigned, address, address, address);

struct refresh_state {
    int pid;
    unsigned page;
};
#ifdef NX_MENU_HOST_TEST
static struct refresh_state refresh;
#else
extern struct refresh_state refresh; /* Zero-filled tail of the v06 RW segment. */
#endif

static void start_refresh(void)
{
    const char *argv[] = {"/bin/sh", SCRIPT, 0};
    const char *env[] = {"PATH=/bin:/usr/bin:/sbin:/usr/sbin", 0};
    int pid = collection_settings_syscall(4002, 0, 0, 0);
    if (pid == 0) {
        collection_settings_syscall(4011, (address)argv[0], (address)argv, (address)env);
        collection_settings_syscall(4001, 1, 0, 0);
        __builtin_unreachable();
    }
    refresh.pid = pid > 0 ? pid : 0;
    refresh.page = pid > 0 ? REFRESHING : 0;
}

static void poll_refresh(void)
{
    int status = 0;
    int ready = collection_settings_syscall(4007, refresh.pid, (address)&status, 1);
    if (ready == 0 || ready == -4) return; /* Running or interrupted. */
    refresh.page = 0;
    if (ready == refresh.pid && !(status & 255)) {
        unsigned code = (unsigned)status >> 8;
        if (code == 0) refresh.page = 1;
        else if (code >= 2 && code <= 5) refresh.page = code;
#ifdef NX_MMCE_WRITE_RESULTS
        /* '0' + 17..24 selects cardA..cardH and the matching local groups. */
        else if (code >= 17 && code <= 24) refresh.page = code;
#endif
    }
    refresh.pid = 0;
}

__attribute__((section(".text.entry")))
int refresh_menu(void *amx, const int *args)
{
    cell *uri = 0, *digit = 0, original = 0;
    unsigned i, packed, shift, slot = sizeof(PAGE) - sizeof("0.xml"), request = 0;
    int result;
    int was_running = refresh.pid != 0;
    if (was_running) poll_refresh();
    if (args[0] == 16 && args[4] == 0 &&
        guest_call(0x78b530, amx, args[1], (address)&uri, 0) == 0 && uri) {
        packed = uri[0] > 255;
        for (i = 0; i < sizeof(PAGE); i++) {
            unsigned c = packed ? (uri[i/4] >> (24 - 8*(i%4))) & 255 : uri[i];
            if (i == slot) {
                if (c != '0' && c != '0' + CHECK_REQUEST) break;
                request = c - '0';
            } else if (c != (unsigned char)PAGE[i]) break;
        }
        if (i == sizeof(PAGE)) {
            shift = packed ? 24 - 8*(slot%4) : 0;
            digit = uri + (packed ? slot/4 : slot);
            original = *digit;
            if (!request && !was_running) start_refresh();
            *digit = original - (request << shift) + (refresh.page << shift);
        }
    }
    /* Preserve the installed virtual-card and Collection callback chain. */
    result = guest_call(0xb07a60, amx, (address)args, 0, 0);
    if (digit) *digit = original;
    return result;
}
