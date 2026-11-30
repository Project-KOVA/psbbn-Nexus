/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_PS1_IOP_WAIT_H
#define NEXUS_PS1_IOP_WAIT_H

#include <iopcontrol.h>

static unsigned nx_ps1_count(void)
{
    unsigned count;
    __asm__ volatile ("mfc0 %0, $9" : "=r"(count));
    return count;
}

/* Keep the reset waits independent of EE timer alarms. An alarm may fail
 * to wake the waiting thread in PCSX2 while the IOP is rebooting. */
static int nx_ps1_iop_wait(int (*ready)(void))
{
    const unsigned budget = 442368000u; /* About three seconds of EE Count ticks. */
    unsigned start = nx_ps1_count();
    for (unsigned polls = 0; polls < 0x10000000u; ++polls) {
        if (ready()) return 1;
        if (nx_ps1_count() - start >= budget) break;
    }
    return 0;
}

#endif
