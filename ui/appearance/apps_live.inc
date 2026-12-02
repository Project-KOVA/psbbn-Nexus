/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_APPS_PREVIEW
#define NEXUS_APPS_PREVIEW 0
#endif

#if NEXUS_APPS_PREVIEW
#include "../../include/nexus_apps.h"

static void apps_slot(int *cells, const unsigned char *bytes, unsigned size, int rot13)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char rotated[] = "NOPQRSTUVWXYZABCDEFGHIJKLMnopqrstuvwxyzabcdefghijklm0123456789+/";
    const char *table = rot13 ? rotated : alphabet;
    unsigned i, bits = 0, kept = 0, used = 0;
    for (i = 0; i < size; ++i) {
        bits = (bits << 8) | bytes[i ^ 3];
        kept += 8;
        while (kept >= 6) {
            kept -= 6;
            cells[used++] = table[(bits >> kept) & 63];
        }
    }
    if (kept)
        cells[used++] = table[(bits << (6 - kept)) & 63];
    while (used % 4)
        cells[used++] = '=';
    cells[used] = 0;
}

static int apps_reboot(void *amx, const char *token)
{
    enum { GET_KEY = 0x4d0b38, BOOT_INIT = 0x4d0c10 };
    const char *plain[] = {"BootHddApp", "hdd0:PP.NEXUS.RUNTIME:PATINFO", token};
    unsigned char data[184];
    int offset, *scratch, size;
    unsigned i;
    if (!begin_scratch(amx, 253, &offset, &scratch))
        return 0;
    native(GET_KEY, amx, (int[]){4, offset});
    for (i = 0; i < 16; ++i)
        data[i] = ((unsigned char *)scratch)[i];
    apps_slot(scratch, data, 16, 0);
    native(SONIC_SET_SLOT, amx, (int[]){8, 0, offset});
    native(BOOT_INIT, amx, (int[]){0});
    for (i = 0; i < sizeof(plain) / sizeof(plain[0]); ++i) {
        size = guest_call(SONIC_BOOT_DES, (void *)plain[i], (uintptr_t)data, 0, 0);
        if (size <= 0 || size > (int)sizeof(data) || size % 8) {
            end_scratch(amx, offset);
            return 0;
        }
        apps_slot(scratch, data, (unsigned)size, 1);
        native(SONIC_SET_SLOT, amx, (int[]){8, (int)i + 1, offset});
    }
    end_scratch(amx, offset);
    native(SONIC_COMMIT, amx, (int[]){4, 4});
    return 1;
}

static int apps_load_xml(void *amx, const int *args, int *result)
{
    static const char refresh[] = "file:/opt0/bn/script/nexus-apps-refresh.xml";
    static const char prefix[] = "file:/opt0/bn/script/nexus-app-run-";
    char uri[sizeof(prefix) + 12], token[177];
    const char *page;
    int offset, *buffer, count;
    unsigned i;
    if (args[0] != 16 || args[4] || next_instruction(amx) != 0xe004 ||
        !find_script(amx, 2644, 64976) ||
        !library_cells(amx, args[1], uri, sizeof(uri)))
        return 0;
    if (entry_file(amx, args[1], refresh)) {
        page = !vmc_creation_pending() && guest_call(0x911ba0, "/opt0/bn/nexus/apps/worker refresh", 0, 0, 0) == 0
            ? "file:/opt0/bn/script/nexus-apps-live.xml"
            : "file:/opt0/bn/script/nexus-apps-error.xml";
    } else {
        static const char command_prefix[] = "/opt0/bn/nexus/apps/worker launch ";
        char command[sizeof(command_prefix) + 8];
        for (i = 0; i < sizeof(prefix) - 1; ++i)
            if (uri[i] != prefix[i])
                return 0;
        for (i = 0; i < sizeof(command_prefix) - 1; ++i)
            command[i] = command_prefix[i];
        for (i = 0; i < 8; ++i) {
            char c = uri[sizeof(prefix) - 1 + i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
                return 0;
            command[sizeof(command_prefix) - 1 + i] = c;
        }
        for (i = 0; i < 5; ++i)
            if (uri[sizeof(prefix) - 1 + 8 + i] != ".xml"[i])
                return 0;
        command[sizeof(command) - 1] = 0;
        if (!vmc_creation_pending() && guest_call(0x911ba0, command, 0, 0, 0) == 0) {
            count = read_title_state("/opt0/bn/nexus/apps/launch", (unsigned char *)token, sizeof(token));
            if (count > 5 && count < (int)sizeof(token) && !token[count - 1] &&
                token[0] == 'N' && token[1] == 'X' && token[2] == 'A' && token[3] == '1' && token[4] == '|' &&
                apps_reboot(amx, token)) {
                *result = 0;
                return 1;
            }
        }
        page = "file:/opt0/bn/script/nexus-apps-error.xml";
    }
    if (!begin_scratch(amx, 64, &offset, &buffer))
        return 0;
    literal(buffer, page);
    *result = native(XML_LOAD_START, amx, (int[]){16, offset, args[2], args[3], args[4]});
    end_scratch(amx, offset);
    return 1;
}
#endif
