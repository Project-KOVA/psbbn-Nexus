/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "../../src/launch/neutrino_igr_restore.inc"

int main(void)
{
    const uint32_t entry = 0x84300, end = 0xb2b34;
    const uint32_t patched[] = {
        0x8fa30010, 0x3c120008, 0x36524300, 0x24070000, 0x18e00009,
        0, 0x3c04000b, 0x0c000123, 0x34842b34,
    };
    const uint32_t original[] = {
        0x8fa30010, 0x0240302d, 0x8fa50014, 0x8c67000c, 0x18e00009,
        0, 0x3c040008, 0x0c000123, 0x34842000,
    };
    uint32_t code[18];

    memcpy(code, patched, sizeof(patched));
    nx_restore_eeload(code, 9, entry + 4);
    nx_restore_user_memory(code, 9, end + 4);
    assert(!memcmp(code, patched, sizeof(patched)));
    nx_restore_eeload(code, 4, entry);
    nx_restore_user_memory(code + 6, 2, end);
    assert(!memcmp(code, patched, sizeof(patched)));

    memcpy(code + 9, patched, sizeof(patched));
    nx_restore_eeload(code, 18, entry);
    nx_restore_user_memory(code, 18, end);
    assert(!memcmp(code, patched, sizeof(patched)));
    assert(!memcmp(code + 9, patched, sizeof(patched)));

    nx_restore_eeload(code, 9, entry);
    nx_restore_user_memory(code, 9, end);
    assert(!memcmp(code, original, sizeof(original)));
    assert(!memcmp(code + 9, patched, sizeof(patched)));
    nx_restore_eeload(code, 9, entry);
    nx_restore_user_memory(code, 9, end);
    assert(!memcmp(code, original, sizeof(original)));
}
