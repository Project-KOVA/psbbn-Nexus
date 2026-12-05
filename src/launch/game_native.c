/* SPDX-License-Identifier: MIT. Native PS2SDK binding for registered ISO titles. */
#define NEWLIB_PORT_AWARE
#include "nexus_game_bootstrap.h"
#include "nexus_catalog.h"
#include "nexus_library.h"
#include "nexus_sonic_bootstrap.h"
#include <debug.h>
#include <delaythread.h>
#include <errno.h>
#include <fcntl.h>
#include <fileXio_rpc.h>
#include <io_common.h>
#include <kernel.h>
#include <ps2sdkapi.h>
#include <sifrpc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <usbhdfsd-common.h>
_off64_t lseek64(int fd, _off64_t offset, int whence);

static struct nx_game_target target;
static struct nx_iso_info verified_iso;
static char last_message[512];
static int last_is_error;

int nx_game_native_prepare(int argc, char *argv[], char *stock[5], const char **settings)
{
    static char configured[7],dvd[sizeof(target.iso)+5];
    memset(&verified_iso, 0, sizeof(verified_iso));
    if(argc==5&&argv&&argv[1]&&!strncmp(argv[1],"NXL2|",5)) {
        if(strcmp(argv[0],NX_LIBRARY_EXEC)||strcmp(argv[2],"-cwd=pfs0:/neutrino")||
           strcmp(argv[3],"-bsd=ata")||strcmp(argv[4],"-bsdfs=exfat")||
           !nx_game_handoff(argv[1],&target,configured))return 0;
        strcpy(dvd,"-dvd=");strcat(dvd,target.iso);
        stock[0]=argv[0];stock[1]=argv[2];stock[2]=target.usb?"-bsd=usb":argv[3];stock[3]=argv[4];stock[4]=dvd;
        *settings=configured;return 1;
    }
    return nx_game_args(argc, argv, &target, stock, settings);
}
unsigned nx_game_native_media(void) { return target.media; }
const char *nx_game_native_id(void) { return target.game_id; }
const char *nx_game_native_boot(void) { return verified_iso.boot_path; }

static int matches_volume(int fd)
{
    char driver[8] = {0};
    unsigned device = UINT32_MAX;
    int iop_fd = ps2sdk_get_iop_fd(fd);
    struct nx_library_volume volume;
    return iop_fd >= 0 &&
        fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, driver, sizeof(driver)-1) >= 0 &&
        !strcmp(driver, target.usb ? "usb" : "ata") &&
        fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_DEVICE_NUMBER, NULL, 0, &device, sizeof(device)) >= 0 &&
        (target.usb ? device <= 1 : device == 0) &&
        (!target.volume_bytes ||
         (fileXioIoctl2(iop_fd, NX_LIBRARY_VOLUME_IOCTL, NULL, 0, &volume, sizeof(volume)) >= 0 &&
          volume.serial == target.volume_serial && volume.offset == target.volume_offset &&
          volume.bytes == target.volume_bytes));
}

static unsigned ee_count(void)
{
    unsigned count;
    __asm__ volatile("mfc0 %0, $9" : "=r"(count));
    return count;
}

static void wait_for_volume(unsigned microseconds)
{
    if (DelayThread(microseconds) != 0) {
        /* Keep polling when this boot environment cannot allocate a timer alarm. */
        unsigned ticks = (unsigned)((uint64_t)microseconds * 18432 / 125);
        unsigned start = ee_count();
        while (ee_count() - start < ticks) {}
    }
}

static int probe_root(const char *alias)
{
    char path[8];
    snprintf(path, sizeof(path), "%s/", alias);
    int fd = fileXioDopen(path);
    if (fd < 0) return fd;
    fileXioDclose(fd);
    return 0;
}

static int open_usb_iso(const char *path)
{
    enum { USB_WAIT_STEPS = 80 };
    static const char *const aliases[] = {"usb0:", "usb1:", "mass0:", "mass1:"};
    char candidate[NX_GAME_ISO_BYTES + 1];
    int errors[sizeof(aliases) / sizeof(aliases[0])] = {0};
    int wrong_volume = 0;

    if (strcmp(path, target.iso))
        nx_sonic_native_failure("USB ISO path did not match the launch request");
    for (unsigned attempt = 0; attempt <= USB_WAIT_STEPS; ++attempt) {
        for (unsigned unit = 0; unit < sizeof(aliases) / sizeof(aliases[0]); ++unit) {
            snprintf(candidate, sizeof(candidate), "%s%s", aliases[unit], path+5);
            int fd = open(candidate, O_RDONLY);
            errors[unit] = fd < 0 ? errno : 0;
            if (fd < 0) continue;
            /* An alias can resolve to a different partition or device. */
            if (matches_volume(fd)) return fd;
            wrong_volume = 1;
            close(fd);
        }
        if (attempt < USB_WAIT_STEPS) wait_for_volume(100000);
    }

    int usb0 = probe_root(aliases[0]), usb1 = probe_root(aliases[1]);
    int mass0 = probe_root(aliases[2]), mass1 = probe_root(aliases[3]);
    nx_sonic_native_log("ERROR: USB roots %d/%d/%d/%d; ISO open errno %d/%d/%d/%d\n",
                        usb0, usb1, mass0, mass1, errors[0], errors[1], errors[2], errors[3]);
    nx_sonic_native_failure(wrong_volume ? "USB ISO found, but the selected volume did not match" :
                          "Could not open the selected USB ISO after IOP restart");
}

static int open_hdd_iso(const char *path)
{
    enum { HDD_WAIT_STEPS = 20, HDD_WAIT_US = 250000 };
    unsigned attempt = 0;
    int root;

    for (;;) {
        int fd = open(path, O_RDONLY);
        if (fd >= 0) return fd;
        int error = errno;
        if (error != ENODEV && error != ENXIO && error != ENOENT) {
            nx_sonic_native_log("ERROR: HDD ISO open errno %d\n", error);
            errno = error;
            return -1;
        }

        root = probe_root("ata0:");
        if (root == 0) {
            /* The volume may have appeared between the open and the root probe. */
            fd = open(path, O_RDONLY);
            if (fd >= 0) return fd;
            error = errno;
            nx_sonic_native_log("ERROR: HDD volume ready; ISO open errno %d\n", error);
            errno = error;
            return -1;
        }
        if ((root != -ENODEV && root != -ENXIO && root != -ENOENT) ||
            attempt == HDD_WAIT_STEPS) {
            nx_sonic_native_log("ERROR: HDD root %d; ISO open errno %d after %u retries\n",
                                root, error, attempt);
            errno = error;
            return -1;
        }
        ++attempt;
        wait_for_volume(HDD_WAIT_US);
    }
}

int nx_game_native_open(const char *path)
{
    return target.usb ? open_usb_iso(path) : open_hdd_iso(path);
}

/* Retain the loader/adapter ABI while replacing its fixed-title implementation. */
int nx_sonic_iso_size(const char *path, int64_t actual)
{ return nx_game_iso_size(&target, path, actual); }
int nx_sonic_game_id(const char *id) { return nx_game_id(&target, id); }

static int iso_read(void *context, uint64_t offset, void *data, size_t size)
{
    int fd = *(int *)context;
    size_t done = 0;
    if (offset > INT64_MAX || lseek64(fd, (int64_t)offset, SEEK_SET) != (int64_t)offset) return -1;
    while (done < size) {
        int count = read(fd, (char *)data+done, size-done);
        if (count <= 0) return -1;
        done += (size_t)count;
    }
    return 0;
}
int nx_game_native_probe(int fd)
{
    struct nx_reader reader = {&fd, target.bytes, iso_read};
    if (!matches_volume(fd) ||
        nx_iso_probe(&reader, &verified_iso) != NX_ISO_OK ||
        !nx_game_id(&target, verified_iso.game_id)) return 0;
    /* Both cores receive the validated BOOT2 path, including subdirectories. */
    memcpy(verified_iso.boot_path, "cdrom0:", 7);
    size_t n = strlen(verified_iso.boot_path);
    if (n < 2 || strcmp(verified_iso.boot_path+n-2, ";1")) {
        if (n+2 >= sizeof(verified_iso.boot_path)) return 0;
        memcpy(verified_iso.boot_path+n, ";1", 3);
    }
    return 1;
}
void nx_sonic_native_log(const char *format, ...)
{
    char message[sizeof(last_message)];
    va_list args;
    va_start(args, format);
    int count = vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (count <= 0) return;
    fputs(message, stdout);
    int error = !strncmp(message, "ERROR:", 6);
    if (error || (!last_is_error && message[0] != '\n')) {
        strcpy(last_message, message);
        last_is_error = error;
    }
}
_Noreturn void nx_sonic_native_failure(const char *stage)
{
    init_scr();
    scr_printf("\n\n  PSBBN-Nexus: %s\n\n  Launch stopped: %s\n\n", target.game_id, stage);
    if (last_message[0]) scr_printf("  %s\n", last_message);
    scr_printf("  Hold Triangle on the next cold boot for recovery.\n");
    for (;;) SleepThread();
}
int nx_sonic_native_begin(int argc, char *argv[])
{
    char partition[sizeof("hdd0:")+NX_GAME_PARTITION_BYTES];
    if (argc != 5 || !argv || !target.bytes || !nx_game_iso_size(&target, argv[4]+5, (int64_t)target.bytes))
        nx_sonic_native_failure("Game arguments");
    SifInitRpc(0);
    if (fileXioInit() < 0) nx_sonic_native_failure("fileXio init");
    snprintf(partition, sizeof(partition), "hdd0:%s", target.partition);
    if (fileXioMount("pfs0:", partition, FIO_MT_RDONLY) < 0)
        nx_sonic_native_failure("Read-only runtime mount");
    return 0;
}
