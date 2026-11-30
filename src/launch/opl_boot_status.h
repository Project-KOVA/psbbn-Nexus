/* SPDX-License-Identifier: AFL-3.0 */
#ifndef NX_OPL_BOOT_STATUS_H
#define NX_OPL_BOOT_STATUS_H

enum {
    NX_OPL_RESET = 0xFF00FF,     /* Magenta: stock IOP reset. */
    NX_OPL_IMAGE = 0xFF8000,     /* Blue: replacement IOP image and modules. */
    NX_OPL_DISC = 0x0080FF,      /* Amber: loading the game ELF from cdrom0:. */
    NX_OPL_ELF_ERROR = 0x0000FF, /* Red: the ELF load returned an error. */
};

extern int nx_opl_boot_active;

static inline void nx_opl_boot_status(unsigned int color)
{
    if (nx_opl_boot_active)
        BGCOLND(color);
}

static inline u32 nx_opl_boot_clock(void)
{
    u32 ticks;
    __asm__ volatile("mfc0 %0, $9" : "=r"(ticks));
    return ticks;
}

static inline void nx_opl_boot_check(u32 started)
{
    /* EE Count wraps in about 14.6 seconds. Each deadline is shorter. */
    if (nx_opl_boot_active && (u32)(nx_opl_boot_clock() - started) >= 8u * 294912000u) {
        for (;;)
            SleepThread();
    }
}

static inline void nx_opl_boot_require(int ok)
{
    if (nx_opl_boot_active && !ok) {
        for (;;)
            SleepThread();
    }
}

#endif
