/* SPDX-License-Identifier: MIT
 * Signed top_list passes a writable URI buffer to xmlLoadStart. Dispatch
 * the card action before loading its real result page. No AMX heap needed.
 */
#define PAGE "file:/opt0/bn/script/card0.xml"
#define SCRIPT "/opt0/bn/nexus/library/refresh-all"
typedef unsigned int cell;
typedef __UINTPTR_TYPE__ address;
extern int guest_call(unsigned, void *, address, address, address);
extern int collection_settings_syscall(unsigned, address, address, address);

static int run_refresh(void)
{
    const char *argv[] = {"/bin/sh", SCRIPT, 0};
    const char *env[] = {"PATH=/bin:/usr/bin:/sbin:/usr/sbin", 0};
    int status = 0, result;
    int pid = collection_settings_syscall(4002, 0, 0, 0);
    if (pid == 0) {
        collection_settings_syscall(4011, (address)argv[0], (address)argv, (address)env);
        collection_settings_syscall(4001, 1, 0, 0);
        __builtin_unreachable();
    }
    if (pid < 0) return 0;
    do {
        result = collection_settings_syscall(4007, pid, (address)&status, 0);
    } while (result == -4);
    if (result != pid || (status & 255)) return 0;
    switch (status >> 8) {
    case 0: return 1; /* Catalog committed */
    case 2: return 2; /* Card read completed, zero rows */
    case 3: return 3; /* Card enumeration failed */
    case 4: return 4; /* Catalog or worker failed */
    case 5: return 5; /* Virtual card operation active */
    default: return 0;
    }
}

__attribute__((section(".text.entry")))
int refresh_menu(void *amx, const int *args)
{
    cell *uri = 0, *digit = 0, original = 0;
    unsigned i, packed, shift, slot = sizeof(PAGE) - sizeof("0.xml");
    int result;
    if (args[0] == 16 && args[4] == 0 &&
        guest_call(0x78b530, amx, args[1], (address)&uri, 0) == 0 && uri) {
        packed = uri[0] > 255;
        for (i = 0; i < sizeof(PAGE); i++) {
            unsigned c = packed ? (uri[i/4] >> (24 - 8*(i%4))) & 255 : uri[i];
            if (c != (unsigned char)PAGE[i]) break;
        }
        if (i == sizeof(PAGE)) {
            shift = packed ? 24 - 8*(slot%4) : 0;
            digit = uri + (packed ? slot/4 : slot);
            original = *digit;
            *digit = original + ((unsigned)run_refresh() << shift);
        }
    }
    /* Preserve the installed virtual-card and Collection callback chain. */
    result = guest_call(0xb07a60, amx, (address)args, 0, 0);
    if (digit) *digit = original;
    return result;
}
