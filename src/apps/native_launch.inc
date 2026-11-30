/* SPDX-License-Identifier: MIT */
#include "nexus_apps.h"
#include <elf-loader.h>

static int app_read_elf(void *context, uint32_t offset, void *out, size_t bytes)
{
    int fd = *(const int *)context;
    return lseek(fd, offset, SEEK_SET) != (off_t)offset || read(fd, out, bytes) != (ssize_t)bytes;
}

static void app_native_launch(const char *path)
{
    int fd;
    off_t bytes;
    SifInitRpc(0);
    if (!nx_app_native_path(path))
        nx_sonic_native_failure("Invalid Apps Channel path");
    if (path[0] == 'a') {
        if (fileXioInit() < 0 ||
            fileXioMount("pfs0:", "hdd0:PP.NEXUS.RUNTIME", FIO_MT_RDONLY) < 0 ||
            chdir("pfs0:/neutrino") ||
            load_config_file("system", NULL) < 0 ||
            load_config_file("bsd", "ata") < 0 ||
            load_config_file("bsdfs", "exfat") < 0 ||
            modlist_load(&drv.mod, MOD_ENV_LE) < 0 ||
            nx_start_load_environment() < 0)
            nx_sonic_native_failure("Apps Channel HDD driver");
    }
    sbv_patch_disable_prefix_check();
    fd = open(path, O_RDONLY);
    if (fd < 0)
        nx_sonic_native_failure("App or storage unavailable");
    bytes = lseek(fd, 0, SEEK_END);
    if (bytes < 0 || !nx_app_elf(app_read_elf, &fd, (uint32_t)bytes)) {
        close(fd);
        nx_sonic_native_failure("Invalid PS2 app ELF");
    }
    close(fd);
    LoadELFFromFile(path, 0, NULL);
    nx_sonic_native_failure("Apps Channel loader returned");
}
