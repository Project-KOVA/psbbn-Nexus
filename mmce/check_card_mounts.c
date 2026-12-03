/* SPDX-License-Identifier: MIT. Host fixtures for the MMCE writer's ownership check. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static const char *mount_table;
static const char *swap_table;
static unsigned root_device, mounted_device, swap_device;

static FILE *fixture_open(const char *name, const char *mode)
{
    const char *text = !strcmp(name, "/proc/mounts") ? mount_table : swap_table;
    return text ? fmemopen((void *)text, strlen(text), mode) : NULL;
}

static int fixture_stat(const char *path, struct stat *result)
{
    memset(result, 0, sizeof(*result));
    result->st_dev = !strcmp(path, "/") ? root_device : mounted_device;
    if (!strcmp(path, "/dev/hda2")) {
        result->st_mode = S_IFBLK;
        result->st_rdev = swap_device;
    }
    return 0;
}

#define stat(path, result) fixture_stat(path, result)
#define fopen fixture_open
#include "../src/vmc/internal_device.h"
#undef fopen
#undef stat

int main(void)
{
    root_device = 0x301;
    mounted_device = 0x304;
    swap_device = 0x302;
    mount_table = "/dev/root / ext2 rw 0 0\n/dev/hda4 /opt0 ext2 rw 0 0\n";
    swap_table = "Filename Type Size Used Priority\n/dev/hda2 partition 32 0 -1\n";
    assert(expected_mounts());
    root_device = 0x1601;
    assert(!expected_mounts());
    root_device = 0x301;
    mounted_device = 0x1601;
    assert(!expected_mounts());
    mounted_device = 0x304;
    swap_device = 0x1602;
    assert(!expected_mounts());
    swap_table = "Filename Type Size Used Priority\n/dev/hdc2 partition 32 0 -1\n";
    assert(!expected_mounts());
    swap_table = "Filename Type Size Used Priority\n";
    mount_table = "/dev/hdc1 /games ext2 rw 0 0\n";
    assert(!expected_mounts());
    mount_table = NULL;
    assert(!expected_mounts());
    puts("Validated the card-root mount and swap ownership checks.");
    return 0;
}
