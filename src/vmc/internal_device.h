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
    static const char *const mountpoint[] = {0,"/",0,0,"/opt0","/net","/bntmp","/opt1","/opt2","/channels"};
    char line[512], source[128], target[128], type[32];
    FILE *file = fopen("/proc/mounts", "r");
    int ok = file != 0;
    if (!file) return 0;
    while (fgets(line, sizeof(line), file)) {
        unsigned int part;
        if (!strchr(line, '\n') || sscanf(line, "%127s %127s %31s", source, target, type) != 3) { ok = 0; break; }
        if (!strcmp(type, "exfat") || !strncmp(type, "fuse", 4)) { ok = 0; break; }
        if (strncmp(source, NXV_FIXED_DEVICE, sizeof(NXV_FIXED_DEVICE)-1)) continue;
        part = (unsigned int)(source[sizeof(NXV_FIXED_DEVICE)-1]-'0');
        if (part >= sizeof(mountpoint) / sizeof(mountpoint[0]) || source[sizeof(NXV_FIXED_DEVICE)] ||
            !mountpoint[part] || strcmp(target, mountpoint[part])) { ok = 0; break; }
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
