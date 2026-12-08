/* SPDX-License-Identifier: AFL-3.0 */
#define NEWLIB_PORT_AWARE
#include <debug.h>
#include <elf.h>
#include <fileXio_rpc.h>
#include <fileio.h>
#include <hdd-ioctl.h>
#include <iopcontrol.h>
#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>

/* Use the same installed loader path and handoff as OSDMenu's $PSBBN entry. */
#define SYSTEM_PARTITION "hdd0:__system"
#define LOADER_PATH "/p2lboot/osdboot.elf"
#define MOUNT_POINT "pfs0:"
#define LOADER_START 0x01800000u
#define LOADER_LIMIT 0x01a00000u

#define DECLARE_IRX(name) extern unsigned char name[]; extern unsigned int size_##name
DECLARE_IRX(iomanX_irx);
DECLARE_IRX(fileXio_irx);
DECLARE_IRX(ps2dev9_irx);
DECLARE_IRX(bdm_irx);
DECLARE_IRX(ata_bd_irx);
DECLARE_IRX(ps2hdd_osd_irx);
DECLARE_IRX(ps2fs_irx);

static const char hdd_args[] = "-o\0" "4\0" "-n\0" "20";
static const char pfs_args[] = "-m\0" "2\0" "-o\0" "10\0" "-n\0" "40";
static char boot_path[] = SYSTEM_PARTITION ":pfs:" LOADER_PATH;

static void delay_ticks(uint32_t ticks)
{
    const uint32_t start = cpu_ticks();
    while ((uint32_t)(cpu_ticks() - start) < ticks)
        __asm__ volatile ("nop");
}

static void fail(const char *message, int result)
{
    scr_printf("\n%s (%d).\nReset the PS2 to return to your launcher.\n", message, result);
    for (;;)
        SleepThread();
}

static void start_hdd(void)
{
    /* The DEV9 module is the existing Nexus build of PS2SDK's storage driver. */
    const struct {
        const char *name;
        const unsigned char *image;
        unsigned int size;
        unsigned int args_len;
        const char *args;
    } modules[] = {
        { "IOMANX", iomanX_irx, size_iomanX_irx, 0, NULL },
        { "FILEXIO", fileXio_irx, size_fileXio_irx, 0, NULL },
        { "DEV9", ps2dev9_irx, size_ps2dev9_irx, 0, NULL },
        { "BDM", bdm_irx, size_bdm_irx, 0, NULL },
        { "ATA", ata_bd_irx, size_ata_bd_irx, 0, NULL },
        { "APA", ps2hdd_osd_irx, size_ps2hdd_osd_irx, sizeof hdd_args, hdd_args },
        { "PFS", ps2fs_irx, size_ps2fs_irx, sizeof pfs_args, pfs_args },
    };

    for (unsigned int i = 0; i < sizeof modules / sizeof modules[0]; i++) {
        int status = 0;
        const int id = SifExecModuleBuffer((void *)modules[i].image, modules[i].size,
                                           modules[i].args_len, modules[i].args, &status);
        if (id < 0 || status < 0 || (status & 3) == 1)
            fail(modules[i].name, id < 0 ? id : status);
        if (modules[i].image == ata_bd_irx)
            delay_ticks(294912000u);
    }
}

/* Check the load range before passing the installed ELF to the IOP loader. */
static unsigned int inspect_loader(void)
{
    Elf32_Ehdr header;
    Elf32_Phdr segment;
    unsigned int entry = 0;
    const int fd = fileXioOpen(MOUNT_POINT LOADER_PATH, FIO_O_RDONLY, 0);
    if (fd < 0)
        return 0;

    const int size = fileXioLseek(fd, 0, SEEK_END);
    if (size >= (int)sizeof header && fileXioLseek(fd, 0, SEEK_SET) == 0 &&
        fileXioRead(fd, &header, sizeof header) == (int)sizeof header &&
        !memcmp(header.e_ident, "\177ELF\1\1\1", 7) && header.e_machine == EM_MIPS &&
        header.e_type == ET_EXEC && header.e_phentsize == sizeof segment &&
        header.e_phnum > 0 && header.e_phnum <= 16 && header.e_phoff >= sizeof header &&
        header.e_phoff <= (unsigned int)size &&
        header.e_phnum * sizeof segment <= (unsigned int)size - header.e_phoff &&
        fileXioLseek(fd, header.e_phoff, SEEK_SET) == (int)header.e_phoff) {
        for (unsigned int i = 0; i < header.e_phnum; i++) {
            if (fileXioRead(fd, &segment, sizeof segment) != (int)sizeof segment) {
                entry = 0;
                break;
            }
            if (segment.p_type != PT_LOAD)
                continue;
            if (segment.p_vaddr < LOADER_START || segment.p_vaddr >= LOADER_LIMIT ||
                segment.p_memsz > LOADER_LIMIT - segment.p_vaddr ||
                segment.p_filesz > segment.p_memsz || segment.p_offset > (unsigned int)size ||
                segment.p_filesz > (unsigned int)size - segment.p_offset) {
                entry = 0;
                break;
            }
            if ((segment.p_flags & PF_X) && header.e_entry >= segment.p_vaddr &&
                header.e_entry - segment.p_vaddr < segment.p_filesz)
                entry = header.e_entry;
        }
    }

    fileXioClose(fd);
    return entry;
}

int main(void)
{
    init_scr();
    scr_printf("PSBBN Nexus Forwarder\n\nStarting the internal HDD...\n");

    sceSifInitRpc(0);
    unsigned int attempt = 0;
    while (!SifIopReset("", 0)) {
        if (++attempt == 100)
            fail("IOP reset could not start", -1);
        delay_ticks(14745600u);
    }
    attempt = 0;
    while (!SifIopSync()) {
        if (++attempt == 100)
            fail("IOP reset did not finish", -1);
        delay_ticks(14745600u);
    }
    sceSifInitRpc(0);

    if (sbv_patch_enable_lmb() < 0 || sbv_patch_disable_prefix_check() < 0)
        fail("Could not initialize the PS2 loader", -1);
    start_hdd();
    fileXioInit();

    int result = -1;
    for (attempt = 0; attempt < 8; attempt++) {
        result = fileXioMount(MOUNT_POINT, SYSTEM_PARTITION, FIO_MT_RDONLY);
        if (result == 0)
            break;
        delay_ticks(147456000u);
    }
    if (result != 0)
        fail("Could not mount __system on the internal HDD", result);

    const unsigned int entry = inspect_loader();
    if (entry == 0) {
        fileXioUmount(MOUNT_POINT);
        fail("Nexus loader is missing or unreadable", -1);
    }

    scr_printf("Starting the installed Nexus loader...\n");
    t_ExecData target = {0};
    result = SifLoadElf(MOUNT_POINT LOADER_PATH, &target);
    SifLoadFileExit();
    fileXioUmount(MOUNT_POINT);
    if (result != 0)
        fail("Nexus loader did not load", result);
    if (target.epc != entry)
        fail("Nexus loader entry point changed", -1);

    fileXioDevctl("hdd0:", HDIOC_IDLEIMM, NULL, 0, NULL, 0);
    fileXioDevctl("dev9x:", DDIOC_OFF, NULL, 0, NULL, 0);
    sceSifExitRpc();
    sceSifExitCmd();
    FlushCache(0);
    FlushCache(2);

    char *argv[] = { boot_path, NULL };
    result = ExecPS2((void *)target.epc, (void *)target.gp, 1, argv);
    fail("Nexus loader returned", result);
    return 1;
}
