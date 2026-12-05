/* SPDX-License-Identifier: MIT. Shared ownership of the Nexus exFAT volume. */
#ifndef NEXUS_VMC_INTERNAL_DEVICE_H
#define NEXUS_VMC_INTERNAL_DEVICE_H
#include "nexus_old_linux.h"
#include "nexus_vmc_fixed.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static int expected_mounts(void)
{
    char line[512], source[128], target[128], type[32];
    struct stat st;
    FILE *file;
    int ok = 1;
    /* Only the card owns the running root. Refuse a mounted physical IDE
     * partition including mounts reached through another device name. */
    if (stat("/", &st) || st.st_dev != 0x301u) return 0;
    file = fopen("/proc/mounts", "r");
    if (!file) return 0;
    while (fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n') || sscanf(line, "%127s %127s %31s", source, target, type) != 3 ||
            !strcmp(type, "exfat") || !strncmp(type, "fuse", 4) || !strncmp(source, "/dev/hdc", 8)) {
            ok = 0; break;
        }
        if (stat(target, &st) || (st.st_dev & 0xffc0u) == NX_MMCE_INTERNAL_RDEV) { ok = 0; break; }
    }
    if (ferror(file)) ok = 0;
    fclose(file);
    if (!ok) return 0;
    file = fopen("/proc/swaps", "r");
    if (!file) return 0;
    if (!fgets(line, sizeof(line), file) || strncmp(line, "Filename", 8)) ok = 0;
    while (ok && fgets(line, sizeof(line), file)) {
        /* The card profile reserves hda2 for swap. An active disk or swap
         * file on any other medium prevents raw exFAT access. */
        if (!strchr(line, '\n') || sscanf(line, "%127s", source) != 1 ||
            strcmp(source, "/dev/hda2") || stat(source, &st) ||
            !S_ISBLK(st.st_mode) || st.st_rdev != 0x302u) ok = 0;
    }
    if (ferror(file)) ok = 0;
    fclose(file);
    return ok;
}

static int take_internal_locks_except(int locks[4], int held)
{
    static const char *const paths[] = {NXV_CREATOR_LOCK,NXV_LIBRARY_LOCK,NXV_PS1_LOCK,NXV_APPS_LOCK};
    unsigned int i;
    for (i=0;i<4;++i) {
        struct nx_linux_metadata st;
        int fd;
        if ((int)i==held) { locks[i]=-1; continue; }
        fd=open(paths[i],O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0600);
        if(fd<0 || nx_linux_fstat64_metadata(fd,&st) || !S_ISREG(st.mode) || flock(fd,LOCK_EX|LOCK_NB)) {
            if(fd>=0) close(fd);
            while(i) { --i; if(locks[i]>=0) close(locks[i]); }
            return 0;
        }
        locks[i]=fd;
    }
    return 1;
}
#ifndef NX_PS1_SET_TRANSACTION
static int take_internal_locks(int locks[4]) { return take_internal_locks_except(locks,-1); }
#endif
#endif
