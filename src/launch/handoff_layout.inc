/* SPDX-License-Identifier: AFL-3.0
 * Nexus preflight of the pinned Neutrino/LUNA module-table construction.
 * No destination memory is written by this planner.
 */
struct nx_irx_layout { unsigned reserved, entries; size_t ioprp_bytes, module_end, total_end; };

static int nx_module_span(struct SModule *m, size_t *cursor, size_t capacity)
{
    if (!m || !m->pData || m->iSize <= 0 || m->arg_len < 0 || m->arg_len > 256 ||
        (m->arg_len && (!m->args || m->args[m->arg_len-1]))) return -1;
    if (nx_handoff_reserve(cursor, (size_t)m->iSize, 1, capacity) < 0 ||
        nx_handoff_reserve(cursor, (size_t)m->arg_len, 16, capacity) < 0) return -1;
    return 0;
}

static int nx_plan_irx(int dvd_active, struct nx_irx_layout *out)
{
    struct nx_irx_layout p = {0};
    uintptr_t base = (uintptr_t)sys.eecore.ModStorageStart;
    size_t checksum_bytes = EEC_MOD_CHECKSUM_COUNT * 4096U;
    if (!out || !nx_handoff_region(base, 0, checksum_bytes) ||
        drv.mod.count < 0 || drv.mod.count > DRV_MAX_MOD ||
        drv.fake.count < 0 || drv.fake.count > MODULE_SETTINGS_MAX_FAKE_COUNT ||
        sys.cheats_count < 0 || sys.cheats_count > 510 || (sys.cheats_count & 1) ||
        (sys.cheats_count && !sys.cheats)) goto invalid;
    size_t capacity = 0x100000 - base;
    unsigned old_slots = 1 + (drv.fake.count > 0), imgdrv = 0, udnl = 0;
    p.entries = 3; /* IOPRP, mandatory IMGDRV, optional-but-reserved UDNL */
    for (int i = 0; i < drv.mod.count; ++i) {
        struct SModule *m = &drv.mod.mod[i];
        if (!(m->env & MOD_ENV_EE)) continue;
        size_t check = 0;
        if (nx_module_span(m, &check, capacity) < 0) goto invalid;
        if (m->sIOPRP) {
            if (strcmp(m->sIOPRP, "EESYNC") && strcmp(m->sIOPRP, "CDVDMAN") && strcmp(m->sIOPRP, "CDVDFSV")) goto invalid;
            for (int j = 0; j < i; ++j)
                if (drv.mod.mod[j].sIOPRP && !strcmp(drv.mod.mod[j].sIOPRP, m->sIOPRP)) goto invalid;
            continue;
        }
        ++old_slots;
        if (m->sFunc && !strcmp(m->sFunc, "IMGDRV")) ++imgdrv;
        else if (m->sFunc && !strcmp(m->sFunc, "UDNL")) ++udnl;
        else {
            if (m->iLoadOrder < 0 || m->iLoadOrder > 40) goto invalid;
            ++p.entries;
        }
    }
    if (imgdrv != 1 || udnl > 1) goto invalid;
    /* Preserve the old padding where sufficient; reserve the default UDNL
     * slot even in configurations without a custom UDNL or fake modules. */
    p.reserved = old_slots > p.entries ? old_slots : p.entries;
    size_t cursor = 8; /* target ABI: irxtab_t=8, irxptr_t=16 */
    if (nx_handoff_reserve(&cursor, p.reserved * 16U, 16, capacity) < 0) goto invalid;
    const struct romdir_entry *rom = dvd_active ? ioprp_img_full.romdir : ioprp_img_dvd.romdir;
    size_t template_bytes = dvd_active ? sizeof(ioprp_img_full) : sizeof(ioprp_img_dvd);
    unsigned rom_count = dvd_active ? 7 : 5;
    size_t source = 0, image = 0;
    for (unsigned i = 0; i < rom_count-1; ++i) {
        if (!rom[i].name[0] || !memchr(rom[i].name, 0, sizeof(rom[i].name)) ||
            (rom[i].size && (source > template_bytes || rom[i].size > template_bytes-source))) goto invalid;
        struct SModule *m = modlist_get_by_udnlname(&drv.mod, rom[i].name);
        if (m && !(m->env & MOD_ENV_EE)) goto invalid;
        size_t bytes = m ? (size_t)m->iSize : rom[i].size;
        if (nx_handoff_reserve(&image, bytes, 16, capacity) < 0 ||
            nx_handoff_reserve(&source, rom[i].size, 16, template_bytes+15) < 0) goto invalid;
    }
    if (rom[rom_count-1].name[0]) goto invalid;
    p.ioprp_bytes = image;
    struct SModule *image_driver = modlist_get_by_func(&drv.mod, "IMGDRV");
    if (!image_driver || !(image_driver->env & MOD_ENV_EE) ||
        nx_handoff_reserve(&cursor, image, 1, capacity) < 0 ||
        nx_module_span(image_driver, &cursor, capacity) < 0) goto invalid;
    struct SModule *custom_udnl = modlist_get_by_func(&drv.mod, "UDNL");
    if (custom_udnl && (!(custom_udnl->env & MOD_ENV_EE) || nx_module_span(custom_udnl, &cursor, capacity) < 0)) goto invalid;
    for (int order = 0; order <= 40; ++order) for (int i = 0; i < drv.mod.count; ++i) {
        struct SModule *m = &drv.mod.mod[i];
        if (!(m->env & MOD_ENV_EE) || m->sIOPRP || m->iLoadOrder != order ||
            (m->sFunc && (!strcmp(m->sFunc, "IMGDRV") || !strcmp(m->sFunc, "UDNL")))) continue;
        if (nx_module_span(m, &cursor, capacity) < 0) goto invalid;
    }
    p.module_end = cursor;
    if (sys.cheats_count && nx_handoff_reserve(&cursor, ((size_t)sys.cheats_count+2)*4, 1, capacity) < 0) goto invalid;
    p.total_end = cursor;
    if (!nx_handoff_region(base, cursor, checksum_bytes)) goto invalid;
    *out = p;
    return 0;
invalid:
    printf("ERROR: unsafe or unsupported Neutrino module-memory layout\n");
    return -1;
}
