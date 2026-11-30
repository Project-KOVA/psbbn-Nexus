/* SPDX-License-Identifier: AFL-3.0
 * Nexus OPL-only route using the pinned Neutrino/LUNA load-environment services.
 * OPL compatibility/display settings remain in its own prepared payloads.
 */
static int nx_opl_loader_main(void)
{
    int64_t bytes = 0;
    uint32_t layer1 = 0;
    const char *path = sys.sDVDMode;
    if (!sys.sBSD || strcmp(sys.sBSD, "ata") || !sys.sBSDFS || strcmp(sys.sBSDFS, "exfat") ||
        !path || strncmp(path, "ata0:/", 6) || sys.bQuickBoot || sys.sCFGFile ||
        sys.sATA0File || sys.sATA1File || sys.sMC0File || sys.sMC1File) {
        printf("ERROR: unsupported Nexus OPL storage request\n");
        return -1;
    }
    if (load_config_file("bsd", "ata") < 0 || load_config_file("bsdfs", "exfat") < 0) {
        printf("ERROR: OPL ATA/exFAT service configuration\n");
        return -1;
    }
    /* LE includes shared DEV9/ATA services. EE-only Neutrino descriptors in
     * system/bsdfs config are never read, preflighted or installed here. */
    if (!modlist_get_by_name(&drv.mod, "fileXio.irx") || modlist_load(&drv.mod, MOD_ENV_LE) < 0) {
        printf("ERROR: OPL load-environment files unavailable\n");
        return -1;
    }
    if (nx_start_load_environment() < 0) return -1;
    int fd = nx_open_validated_iso(path, &bytes, &layer1);
    if (fd < 0) return -1;
    if (close(fd) < 0 || !nx_game_native_boot()[0]) {
        printf("ERROR: validated OPL ISO could not be finalized\n");
        return -1;
    }
    int error = nx_sonic_opl_launch(path, nx_game_native_id(), bytes, layer1,
                                    opl_display, opl_compatibility, shared_card);
    printf("ERROR: OPL launch returned (%d)\n", error);
    return -1;
}
