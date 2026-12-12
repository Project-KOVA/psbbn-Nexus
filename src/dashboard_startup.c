/* SPDX-License-Identifier: MIT
 * Nexus HDD startup, exact RC8 English dashboard adaptation.
 * Keyboard ordering/settings reuse reference: ReNavi open-bn ffacb0dd5041,
 * AKuHAK and contributors; upstream project changes are MIT licensed.
 * Timing follows the BN_BOOTTRACE idea, using Linux uptime throughout.
 */
#include <stdint.h>

extern int nx_startup_call(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
extern int nx_startup_syscall(int, uintptr_t, uintptr_t, uintptr_t);
extern int nx_original_pad(void *, const int *);
extern void nx_keyboard_init(void);

static int settings_read, settings_result, tracing, menu_polled, dpad_returned;

#ifdef NX_STARTUP_TEST
extern unsigned nx_startup_test_word(const void *);
#define word nx_startup_test_word
#else
static unsigned word(const void *p) { return *(const uint32_t *)p; }
#endif
static int same(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

/* Logging is optional and never calls libc or changes its errno. A failed
 * diagnostic read/write has no effect on the dashboard or its input. */
static void mark(const char *label)
{
    char uptime[64], line[128];
    const char *prefix = "nexus-boot ";
    int fd, n, used = 0, i = 0;
    if (!tracing) return;
    fd = nx_startup_syscall(4005, (uintptr_t)"/proc/uptime", 0, 0);
    if (fd < 0) return;
    n = nx_startup_syscall(4003, fd, (uintptr_t)uptime, sizeof(uptime));
    nx_startup_syscall(4006, fd, 0, 0);
    if (n <= 0) return;
    while (*prefix) line[used++] = *prefix++;
    while (i < n && uptime[i] >= '0' && uptime[i] <= '9' && used < 40)
        line[used++] = uptime[i++];
    if (i < n && uptime[i] == '.') {
        line[used++] = uptime[i++];
        while (i < n && uptime[i] >= '0' && uptime[i] <= '9' && used < 50)
            line[used++] = uptime[i++];
    }
    line[used++] = ' ';
    while (*label && used < (int)sizeof(line) - 1) line[used++] = *label++;
    line[used++] = '\n';
    nx_startup_syscall(4004, 2, (uintptr_t)line, used);
}

int nx_first_settings(int apply)
{
    /* getenv's pinned RC8 GOT slot; the original GP is 0x100d9910. */
    tracing = nx_startup_call(word((void *)0x100d37c4),
                             (uintptr_t)"NEXUS_BOOTTRACE", 0, 0, 0) != 0;
    mark("settings_start");
    settings_result = nx_startup_call(0x48fc70, apply, 0, 0, 0);
    settings_read = 1;
    mark(settings_result < 0 ? "settings_failed" : "settings_ready");
    return settings_result;
}

int nx_next_settings(int apply)
{
    if (!settings_read || settings_result < 0) {
        settings_result = nx_startup_call(0x48fc70, apply, 0, 0, 0);
        settings_read = 1;
        mark(settings_result < 0 ? "settings_retry_failed" : "settings_retry_ready");
    }
    return settings_result;
}

void nx_finish_keyboard(void)
{
    /* The copied Sony function is PIC and needs its entry address in t9. */
    nx_startup_call((uintptr_t)nx_keyboard_init, 0, 0, 0, 0);
    mark("keyboard_ready");
}

int nx_timed_pad(void *amx, const int *params)
{
    int result = nx_original_pad(amx, params);
    unsigned char *window;
    const unsigned char *base;
    int *pressed = 0;
    if (!tracing || dpad_returned || params[0] != 20 ||
        word((char *)amx + 16) != 0x7ef4) return result;
    base = (const void *)(uintptr_t)word(amx);
    if (word(base + 12) != 2644 || word(base + 16) != 64976) return result;
    window = (void *)(uintptr_t)nx_startup_call(0x484430, 0, 0, 0, 0);
    if (!window || word(window) != 0 || word(window + 24) != 1 ||
        word(window + 88) || !word((void *)0x100db29c) ||
        !same((const char *)(uintptr_t)word(window + 12),
              "file:/opt0/bn/script/top.xml")) return result;
    if (!menu_polled) { menu_polled = 1; mark("top_input_poll"); }
    if (!nx_startup_call(0x78b530, (uintptr_t)amx, params[2], (uintptr_t)&pressed, 0) &&
        pressed && (*pressed & 0xf0)) {
        dpad_returned = 1;
        mark("top_dpad_returned");
    }
    return result;
}
