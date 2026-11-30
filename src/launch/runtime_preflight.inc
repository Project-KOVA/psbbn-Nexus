/* SPDX-License-Identifier: AFL-3.0
 * Nexus preflight for the retained Neutrino/LUNA settings ABI.
 */
    if (!module_get_settings(&mod_ee_core, sizeof(struct ee_core_data))) {
        printf("ERROR: EE core settings unavailable\n");
        return -1;
    }
    const struct { const char *name; size_t size; } required_settings[] = {
        {"cdvdman_emu.irx", sizeof(struct cdvdman_settings_common)},
        {"fakemod.irx", sizeof(struct fakemod_data)},
        {"mc_emu.irx", sizeof(struct mcemu_settings)},
        {"fhi_bd.irx", sizeof(struct fhi_bd)},
        {"mmcefhi.irx", sizeof(struct fhi_fileid)},
        {"udpfs_fhi.irx", sizeof(struct fhi_fileid)}
    };
    for (unsigned r = 0; r < sizeof(required_settings)/sizeof(required_settings[0]); ++r) {
        struct SModule *m = modlist_get_by_name(&drv.mod, required_settings[r].name);
        if (m && !module_get_settings(m, required_settings[r].size)) {
            printf("ERROR: Incomplete module settings: %s\n", m->sFileName);
            return -1;
        }
    }
