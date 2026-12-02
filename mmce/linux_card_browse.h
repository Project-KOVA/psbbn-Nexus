/* SPDX-License-Identifier: GPL-2.0-only */
/* Included in the pinned MMCE block driver. Browse has its own DMA buffers,
 * client and completion, independent of Linux filesystem page I/O. */
#include "nexus_mmce_browse.h"
static DECLARE_MUTEX(browse_lock);
static DECLARE_WAIT_QUEUE_HEAD(browse_wait);
static volatile int browse_done;
static int browse_dead;
static unsigned int browse_sequence;
static ps2sif_clientdata_t browse_client __attribute__((aligned(64)));
static struct nx_mmce_browse browse_tx __attribute__((aligned(64)));
static struct nx_mmce_browse browse_rx __attribute__((aligned(64)));

static void browse_complete(void *unused)
{
    (void)unused;
    browse_done = 1;
    wake_up(&browse_wait);
}

static int browse_call(int bind)
{
    long remaining = RPC_TIMEOUT;
    int rv;
    DECLARE_WAITQUEUE(wait, current);
    browse_done = 0;
    if (bind)
        rv = ps2sif_bindrpc(&browse_client, NX_MMCE_SERVICE, SIF_RPCM_NOWAIT, browse_complete, NULL);
    else
        rv = ps2sif_callrpc(&browse_client, NX_MMCE_RPC, SIF_RPCM_NOWAIT,
                            &browse_tx, sizeof(browse_tx), &browse_rx, sizeof(browse_rx),
                            browse_complete, NULL);
    if (rv < 0) return rv == -SIF_RPCE_SENDP ? -EAGAIN : -EIO;
    add_wait_queue(&browse_wait, &wait);
    while (!browse_done && remaining > 0) {
        set_current_state(TASK_UNINTERRUPTIBLE);
        if (!browse_done) remaining = schedule_timeout(remaining);
    }
    set_current_state(TASK_RUNNING);
    remove_wait_queue(&browse_wait, &wait);
    if (browse_done) return 0;
    browse_dead = 1; /* A late DMA must never overwrite another operation. */
    return -EIO;
}

static int browse_ioctl(unsigned long arg)
{
    int rv;
    struct nx_mmce_browse *local;
    if (!capable(CAP_SYS_ADMIN)) return -EPERM;
    local = kmalloc(sizeof(*local), GFP_KERNEL);
    if (!local) return -ENOMEM;
    rv = -EFAULT;
    if (copy_from_user(local, (void *)arg, sizeof(*local))) goto done;
    rv = -EINVAL;
    if (local->abi != NX_MMCE_ABI || local->operation < NX_MMCE_DIR_OPEN ||
        local->operation > NX_MMCE_PREAD) goto done;
    rv = -EINTR;
    if (down_interruptible(&browse_lock)) goto done;
    rv = -EIO;
    if (browse_dead) goto unlock;
    if (!browse_client.serve) {
        rv = browse_call(1);
        if (rv < 0) goto unlock;
        if (!browse_client.serve) { rv = -ENODEV; goto unlock; }
    }
    browse_tx = *local;
    browse_tx.sequence = ++browse_sequence;
    memset(&browse_rx, 0, sizeof(browse_rx));
    dma_cache_wback_inv((unsigned long)&browse_tx, sizeof(browse_tx));
    dma_cache_wback_inv((unsigned long)&browse_rx, sizeof(browse_rx));
    rv = browse_call(0);
    if (rv < 0) goto unlock;
    if (browse_rx.abi != NX_MMCE_ABI || browse_rx.sequence != browse_sequence ||
        browse_rx.operation != browse_tx.operation) { rv = -EIO; goto unlock; }
    *local = browse_rx;
unlock:
    up(&browse_lock);
    if (!rv && copy_to_user((void *)arg, local, sizeof(*local))) rv = -EFAULT;
done:
    kfree(local);
    return rv;
}
