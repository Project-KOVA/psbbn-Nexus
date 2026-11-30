/* SPDX-License-Identifier: AFL-3.0
 * Nexus finite polling around the pinned PS2SDK reset/sync calls.
 */
static int nx_reset_poll(void *context) { (void)context; return SifIopReset("", 0); }
static int nx_sync_poll(void *context) { (void)context; return SifIopSync(); }
static uint32_t nx_reset_ticks(void *context) { (void)context; return cpu_ticks(); }
static int nx_reset_iop(void)
{
    /* Raw CP0 Count ticks, not a claimed wall-clock duration. The poll ceiling
     * also terminates when the counter does not advance in a host/debug stub.
     * This cannot interrupt an SDK call which itself never returns. */
    if (nx_handoff_wait(nx_reset_poll, nx_reset_ticks, NULL, UINT32_C(0x40000000), UINT32_C(0x10000000)) != NX_WAIT_OK) {
        printf("ERROR: IOP reset request exceeded its retry budget\n");
        return -1;
    }
    if (nx_handoff_wait(nx_sync_poll, nx_reset_ticks, NULL, UINT32_C(0x40000000), UINT32_C(0x10000000)) != NX_WAIT_OK) {
        printf("ERROR: IOP synchronization exceeded its retry budget\n");
        return -1;
    }
    return 0;
}
