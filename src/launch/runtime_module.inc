/* SPDX-License-Identifier: AFL-3.0
 * Nexus adaptation of the pinned Neutrino/LUNA module loader. Upstream source
 * and notices remain in the isolated build; see its sources.json chain.
 */
int module_load(struct SModule *mod)
{
    char path[MAX_FILENAME];
    void *data = NULL;
    size_t size = 0;
    if (!mod || !mod->sFileName) return -1;
    if (mod->pData) return mod->iSize > 0 ? 0 : -1;
    mod->iSize = 0;
    int length = snprintf(path, sizeof(path), "%s%s", g_modules_prefix, mod->sFileName);
    if (length < 0 || (size_t)length >= sizeof(path) ||
        nx_runtime_read_file(path, 2*1024*1024, &data, &size) < 0) {
        printf("ERROR: Runtime read failed: %s\n", mod->sFileName);
        return -1;
    }
    /* The sole .elf is the exact pinned Neutrino EE core. Its reserved range
     * ends before the normal module table; alternate cores need a new pin. */
    size_t n = strlen(mod->sFileName);
    int ee = n >= 4 && !strcmp(mod->sFileName+n-4, ".elf");
    if (!nx_runtime_elf(data, size, ee ? 0x84000 : 0, ee ? 0x95000 : 0)) {
        printf("ERROR: Invalid runtime ELF: %s\n", mod->sFileName);
        free(data);
        return -1;
    }
    mod->pData = data;
    mod->iSize = size;
    return 0;
}
