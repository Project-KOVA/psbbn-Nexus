/* SPDX-License-Identifier: AFL-2.0
 * Expansion-bay initialization based on PS2SDK DEV9 (Marcus R. Brown) and
 * the KernelLoader Linux DEV9/HDD setup (Marcus R. Brown and Mega Man).
 * Linux owns ATA commands. The existing IOP relay owns the DEV9 interrupt.
 */
#include "nexus_mmce_dev9.h"
#include <atahw.h>
#include <dev9regs.h>
#include <irx.h>
#include <thbase.h>

IRX_ID("nexus_expbay", 1, 1);
thbase_IMPORTS_start
I_DelayThread
thbase_IMPORTS_end

#define SSBUS_REG(address) (*(volatile u32 *)(address))

int _start(int argc, char **argv)
{
    USE_DEV9_REGS;
    USE_SPD_REGS;
    USE_ATA_REGS;
    unsigned attempt;
    u16 capabilities, drive_sense;

    (void)argc;
    (void)argv;
    if ((DEV9_REG(DEV9_R_REV) & 0xf0) != DEV9_DEV9C_9611 ||
        (DEV9_REG(DEV9_R_1462) & 1))
        return NEXUS_DEV9_UNAVAILABLE;

    SSBUS_REG(0xbf801420) = 0x51011;
    SSBUS_REG(0xbf801418) = 0xe01a3043;
    SSBUS_REG(0xbf80141c) = 0xef1a3043;
    if (!(DEV9_REG(DEV9_R_POWER) & 4)) {
        DEV9_REG(DEV9_R_1466) = 1;
        DEV9_REG(DEV9_R_1464) = 0;
        DEV9_REG(DEV9_R_1460) = 0;
        DEV9_REG(DEV9_R_POWER) = (DEV9_REG(DEV9_R_POWER) & ~1u) | 4;
        DelayThread(500000);
        DEV9_REG(DEV9_R_1460) |= 1;
        DEV9_REG(DEV9_R_POWER) |= 1;
        DelayThread(500000);
    }

    capabilities = SPD_REG16(SPD_R_REV_3);
    drive_sense = SPD_REG16(SPD_R_REV_8);
    if (capabilities == 0xffff || drive_sense == 0xffff ||
        !(capabilities & SPD_CAPS_ATA) || !(drive_sense & 2))
        return NEXUS_DEV9_UNAVAILABLE;

    DEV9_REG(DEV9_R_1464) = 3;
    SPD_REG16(SPD_R_INTR_MASK) = 0;
    SPD_REG16(SPD_R_PIO_MODE) = 0x92;
    SPD_REG16(SPD_R_IF_CTRL) = SPD_IF_ATA_RESET;
    DelayThread(100);
    SPD_REG16(SPD_R_IF_CTRL) = 0x48;
    DelayThread(3000);
    ata_hwport->r_control = 6;
    DelayThread(100);
    ata_hwport->r_control = 2;
    DelayThread(3000);
    ata_hwport->r_select = 0xa0;
    DelayThread(100);

    /* Bound spin-up here. The Linux IDE probe does the actual IDENTIFY. */
    for (attempt = 0; attempt < 50; ++attempt) {
        u16 status = ata_hwport->r_control & 0xff;
        if (status != 0xff && (status & ATA_STAT_READY) &&
            !(status & (ATA_STAT_BUSY | ATA_STAT_DRQ))) {
            DEV9_REG(DEV9_R_1466) = 0;
            SPD_REG16(SPD_R_INTR_MASK) = SPD_INTR_ATA;
            return NEXUS_DEV9_EXPBAY;
        }
        DelayThread(100000);
    }
    return NEXUS_DEV9_UNAVAILABLE;
}
