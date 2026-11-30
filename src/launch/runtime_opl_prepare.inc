/* SPDX-License-Identifier: AFL-3.0
 * Nexus checked loading for the retained LUNA/OPL ATA payload adapter.
 */
static void runtime_opl_clear(void)
{
    for (unsigned i = 0; i < PAYLOAD_COUNT; ++i) {
        free(files[i].data);
        files[i] = (struct payload){0};
    }
    disc = NULL;
    config = NULL;
    core = NULL;
    segment = NULL;
}

int nx_sonic_opl_prepare(int shared_card)
{
    static const char *const names[PAYLOAD_COUNT] = {"ee_core.elf", "bdm_ata_cdvdman.irx", "cdvdfsv.irx",
        "eesync-nano.irx", "IOPRP.img", "udnl.irx", "imgdrv.irx", "resetspu.irx", "luna_mcemu.irx"};
    int error = -EINVAL;
    runtime_opl_clear();
    for (unsigned i = 0; i < (shared_card ? PAYLOAD_COUNT : MCEMU); ++i) {
        char path[48];
        void *data = NULL;
        size_t size = 0;
        int length = snprintf(path, sizeof(path), "pfs0:/neutrino/opl/%s", names[i]);
        if (length < 0 || (size_t)length >= sizeof(path)) goto failure;
        error = nx_runtime_read_file(path, PAYLOAD_LIMIT, &data, &size);
        if (error) goto failure;
        files[i] = (struct payload){data, size};
        error = -EINVAL;
        if (i != TEMPLATE && !nx_runtime_elf(data, size, i == CORE ? CORE_START : 0,
                                                       i == CORE ? CORE_END : 0)) goto failure;
    }
    /* The template is raw ROMDIR data, not an ELF. Check the same fixed layout
     * required by build_ioprp while PFS is still accessible. */
    if (files[TEMPLATE].size != 0xf4 ||
        memcmp(files[TEMPLATE].data+28, "\160\0\0\0", 4) ||
        memcmp(files[TEMPLATE].data+44, "\210\0\0\0", 4) || files[TEMPLATE].data[96]) goto failure;
    const OplCdvdSettingsCommon magic = {0x68, 0x68, 0x1234, 0x39393939, "DSKID", 16, 8, 16};
    disc = (OplCdvdSettingsBdm *)find_marker(files[CDVDMAN], sizeof(*disc), &magic, sizeof(magic));
    if (disc && check_core()) return 0;
failure:
    runtime_opl_clear();
    return error;
}
