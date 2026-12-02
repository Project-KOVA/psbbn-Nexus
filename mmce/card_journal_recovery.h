/* Derived from the GPL-3.0-or-later PSBBN-MMCE collection_sync.h recovery path. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
MOD(collection_ata);

static int recover_card_journal(int slot)
{
    report("Checking collection journal before opening saved library\n");
    rpc_dead = 0;
    if (!LOAD(collection_ata) || !bind_service(SUITE_RPC_ID))
        return 0;
    /* The collection service checks/replays an authorized transaction on open.
     * Close it before Linux takes ownership of the system image. */
    if (!remote(10, slot, checks.body_crc) || reply.result != 0)
        return 0;
    return remote(12, 0, 0) && reply.result == 0;
}
