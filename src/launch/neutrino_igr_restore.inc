/* SPDX-License-Identifier: MIT */
/* Match the code emitted by the pinned Neutrino receiver's ee/loader/src/patch.c.
 * Restore only a unique match for this session's core entry and memory limit.
 */
static void nx_restore_eeload(volatile uint32_t *code, unsigned words, uint32_t entry)
{
    volatile uint32_t *match = NULL;
    for (unsigned i = 0; i + 5 <= words; ++i) {
        volatile uint32_t *p = code + i;
        if (p[0] != 0x8fa30010 || p[1] != (0x3c120000 | (entry >> 16)) ||
            p[2] != (0x36520000 | (entry & 0xffff)) || p[3] != 0x24070000 || p[4] != 0x18e00009)
            continue;
        if (match)
            return;
        match = p;
    }
    if (match) {
        match[1] = 0x0240302d;
        match[2] = 0x8fa50014;
        match[3] = 0x8c67000c;
    }
}

static void nx_restore_user_memory(volatile uint32_t *code, unsigned words, uint32_t end)
{
    volatile uint32_t *match = NULL;
    for (unsigned i = 0; i + 3 <= words; ++i) {
        volatile uint32_t *p = code + i;
        if (p[0] != (0x3c040000 | (end >> 16)) || (p[1] & 0xfc000000) != 0x0c000000 ||
            p[2] != (0x34840000 | (end & 0xffff)))
            continue;
        if (match)
            return;
        match = p;
    }
    if (match) {
        match[0] = 0x3c040008;
        match[2] = 0x34842000;
    }
}
