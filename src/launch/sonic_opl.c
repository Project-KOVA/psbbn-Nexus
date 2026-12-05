/* SPDX-License-Identifier: AFL-3.0
 * Fixed-title ATA adaptation of LUNA's opl_ata.c by Danny Nunez (dnunezx).
 * Open PS2 Loader handoff by Ifcaro, jimmikaelkael, Polo and contributors.
 */
#define NEWLIB_PORT_AWARE
#include "nexus_sonic_bootstrap.h"
#include "nexus_sonic_opl.h"
#include "nexus_sonic_settings.h"
#include "opl_ata_abi.h"
#include "coreconfig.h"
#include "modules.h"
#include "cdvd_config.h"
#include "elf.h"
#include "vmc_image.h"
#include "../../../common/include/fhi_bd_config.h"
#include <errno.h>
#include <fcntl.h>
#include <fileXio_rpc.h>
#include <kernel.h>
#include <libcdvd.h>
#include <ps2sdkapi.h>
#include <sifrpc.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

_off64_t lseek64(int fd, _off64_t offset, int whence);

#ifdef NX_OPL_PREVIEW_GSM
#include "opl_gsm_presets.h"
#endif

enum { CORE_START = 0x84000, CORE_END = 0x96e00, MODULES_START = 0x97000,
       MODULES_END = 0xd0000, CLEAR_END = 0xf4000, PAYLOAD_LIMIT = 128 * 1024 };
enum { ATA_IS_48BIT = 0x6840, DISABLE_IGR = 0x20, ENABLE_POFF = 0x100 };
#define OPL_IOP_POFF UINT32_C(0x80000000)

_Static_assert(NX_OPL_MAX_FRAGMENTS == OPL_ATA_MAX_FRAGS, "OPL fragment count");
_Static_assert(sizeof(struct nx_opl_fragment) == sizeof(bd_fragment_t), "SDK fragment ABI");
_Static_assert(offsetof(struct nx_opl_fragment, count) == offsetof(bd_fragment_t, count), "SDK fragment count ABI");
_Static_assert(sizeof(OplCdvdSettingsBdm) == sizeof(struct cdvdman_settings_bdm), "OPL IOP ABI");
_Static_assert(offsetof(OplCdvdSettingsBdm, frags) == offsetof(struct cdvdman_settings_bdm, frags), "OPL fragment ABI");
_Static_assert(sizeof(OplEeCoreConfig) == sizeof(struct EECoreConfig_t), "OPL EE ABI");
_Static_assert(offsetof(OplEeCoreConfig, GsmConfig) == offsetof(struct EECoreConfig_t, GsmConfig), "OPL GSM ABI");
_Static_assert(sizeof(OplModuleTable) == sizeof(irxtab_t), "OPL module table ABI");

enum { CORE, CDVDMAN, CDVDFSV, EESYNC, TEMPLATE, UDNL, IMGDRV, RESETSPU, MCEMU, PAYLOAD_COUNT };
struct payload { unsigned char *data; size_t size; };
static struct payload files[PAYLOAD_COUNT];
static OplCdvdSettingsBdm *disc;
static OplEeCoreConfig *config;
static elf_header_t *core;
static const elf_pheader_t *segment;

/* Exact pinned LUNA kernel handoff code, extracted by the build script. */
#include "opl_kernel.inc"

static unsigned char *find_marker(struct payload file, size_t size, const void *magic, size_t magic_size)
{
    unsigned char *found = NULL;
    for (size_t i = 0; i + size <= file.size; i += 4) {
        if (memcmp(file.data + i, magic, magic_size)) continue;
        if (found) return NULL;
        found = file.data + i;
    }
    return found;
}

static int check_core(void)
{
    struct payload file = files[CORE];
    core = (elf_header_t *)file.data;
    if (file.size < sizeof(*core) || memcmp(core->ident, "\177ELF\1\1\1", 7) ||
        core->type != 2 || core->machine != 8 || core->phentsize != sizeof(elf_pheader_t) ||
        !core->phnum || core->phnum > 4 || (core->phoff & 3) || core->phoff > file.size ||
        core->phnum > (file.size - core->phoff) / sizeof(elf_pheader_t)) return 0;
    const elf_pheader_t *program = (const void *)(file.data + core->phoff);
    const elf_pheader_t *load = NULL;
    for (unsigned i = 0; i < core->phnum; ++i) {
        if (program[i].type != ELF_PT_LOAD) continue;
        if (load) return 0;
        load = &program[i];
    }
    if (!load || !(load->flags & 1) || (uintptr_t)load->vaddr != CORE_START ||
        load->memsz > CORE_END - CORE_START || load->filesz > load->memsz ||
        load->offset > file.size || load->filesz > file.size - load->offset ||
        core->entry < CORE_START || core->entry - CORE_START >= load->filesz) return 0;
    segment = load;
    const uint32_t magic[] = {OPL_ATA_CORE_MAGIC_0, OPL_ATA_CORE_MAGIC_1};
    struct payload data = {file.data + load->offset, load->filesz};
    config = (OplEeCoreConfig *)find_marker(data, sizeof(*config), magic, sizeof(magic));
    return config && ((uintptr_t)config % _Alignof(OplEeCoreConfig)) == 0;
}

int nx_sonic_opl_prepare(int shared_card)
{
    static const char *const names[PAYLOAD_COUNT] = {"ee_core.elf", "bdm_ata_cdvdman.irx", "cdvdfsv.irx",
        "eesync-nano.irx", "IOPRP.img", "udnl.irx", "imgdrv.irx", "resetspu.irx", "luna_mcemu.irx"};
    for (unsigned i = 0; i < (shared_card ? PAYLOAD_COUNT : MCEMU); ++i) {
        char path[48];
        snprintf(path, sizeof(path), "pfs0:/neutrino/opl/%s", names[i]);
        FILE *input = fopen(path, "rb");
        if (!input) return -ENOENT;
        long size = fseek(input, 0, SEEK_END) ? -1 : ftell(input);
        if (size <= 0 || size > PAYLOAD_LIMIT || fseek(input, 0, SEEK_SET)) {
            fclose(input);
            return -EINVAL;
        }
        files[i].size = size;
        files[i].data = malloc(size);
        int ok = files[i].data && fread(files[i].data, 1, size, input) == (size_t)size;
        fclose(input);
        if (!ok) return -EIO;
    }
    const OplCdvdSettingsCommon magic = {0x68, 0x68, 0x1234, 0x39393939, "DSKID", 16, 8, 16};
    disc = (OplCdvdSettingsBdm *)find_marker(files[CDVDMAN], sizeof(*disc), &magic, sizeof(magic));
    return disc && check_core() ? 0 : -EINVAL;
}

static const char *const shared_cards[] = {NX_SHARED_VMC_PATH, NX_SHARED_VMC_SLOT2_PATH};

static int shared_card_map(const char *path, McImageSpec *spec, struct nx_opl_fragment *map,
                           unsigned capacity, unsigned device, int *extended)
{
    if (!capacity || vmc_image_inspect(path, spec) < 0 || spec->cspec.CardSize != NX_SHARED_VMC_BYTES/512)
        return -EINVAL;
    char driver[8] = {0};
    unsigned actual_device = UINT32_MAX;
    int fd = open(path, O_RDWR);
    if (fd < 0) return -ENOENT;
    int iop_fd = ps2sdk_get_iop_fd(fd);
    int count = -1;
    if (iop_fd >= 0 && lseek64(fd, 0, SEEK_END) == NX_SHARED_VMC_BYTES &&
        fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, driver, sizeof(driver)-1) >= 0 &&
        !strcmp(driver, "ata") && fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_DEVICE_NUMBER, NULL, 0,
            &actual_device, sizeof(actual_device)) >= 0 && actual_device == device)
        count = fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_FRAGLIST, NULL, 0, map, capacity*sizeof(*map));
    if (close(fd) < 0 || count <= 0 || (unsigned)count > capacity ||
        !nx_opl_fragment_map(map, count, NX_SHARED_VMC_BYTES, extended)) return -EINVAL;
    return count;
}

static int separate_fragments(const struct nx_opl_fragment *map, unsigned count,
                              const void *others, unsigned other_count)
{
    const unsigned char *data = others;
    for (unsigned j = 0; j < other_count; ++j) {
        struct nx_opl_fragment other;
        memcpy(&other, data + j*sizeof(other), sizeof(other));
        if (!other.count || other.sector > UINT64_MAX - other.count) return 0;
        for (unsigned i = 0; i < count; ++i)
            if (map[i].sector < other.sector + other.count && other.sector < map[i].sector + map[i].count)
                return 0;
    }
    return 1;
}

int nx_sonic_neutrino_vmc(void *bd_settings, void *mc_settings)
{
    struct fhi_bd *bd = bd_settings;
    struct mcemu_settings *mc = mc_settings;
    if (!bd || !mc || memcmp(&bd->drvName, "ata", 4)) return -EINVAL;
    unsigned count = bd->file[FHI_FID_CDVD].frag_count;
    if (!count || bd->file[FHI_FID_CDVD].frag_start || count >= BDM_MAX_FRAGS) return -EINVAL;
    struct nx_opl_fragment map[NX_OPL_MAX_FRAGMENTS] __attribute__((aligned(64)));
    unsigned char *frags = (unsigned char *)bd + offsetof(struct fhi_bd, frags);
    memset(mc, 0, sizeof(*mc));
    for (unsigned i = 0; i < 2; ++i) {
        int extended;
        unsigned capacity = BDM_MAX_FRAGS-count;
        if (capacity > NX_OPL_MAX_FRAGMENTS) capacity = NX_OPL_MAX_FRAGMENTS;
        int found = shared_card_map(shared_cards[i], &mc->card[i], map, capacity, bd->devNr, &extended);
        if (found < 0 || !separate_fragments(map, found, frags, count)) {
            nx_sonic_native_log("Shared PS2 virtual card slot %u unavailable\n", i + 1);
            return found < 0 ? found : -EINVAL;
        }
        memcpy(frags + count*sizeof(*map), map, found*sizeof(*map));
        bd->file[FHI_FID_MC0+i] = (struct fhi_bd_file){count, found, NX_SHARED_VMC_BYTES};
        count += found;
    }
    return 0;
}

static int setup_opl_card(void)
{
    static const uint32_t marker[] = {0xc0defac0, 0xc0defac1};
    OplVmcCard *slot[2];
    for (unsigned i = 0; i < 2; ++i) {
        slot[i] = (void *)find_marker(files[MCEMU], sizeof(*slot[i]), &marker[i], sizeof(marker[i]));
        if (!slot[i]) return -EINVAL;
        memset(slot[i], 0, sizeof(*slot[i]));
    }
    struct nx_opl_fragment map[NX_OPL_MAX_FRAGMENTS] __attribute__((aligned(64)));
    const void *iso = (const unsigned char *)disc + offsetof(OplCdvdSettingsBdm, frags);
    unsigned iso_count = disc->fragfile[0].frag_count;
    if (!iso_count || iso_count > NX_OPL_MAX_FRAGMENTS) return -EINVAL;
    for (unsigned i = 0; i < 2; ++i) {
        McImageSpec spec;
        int extended;
        int found = shared_card_map(shared_cards[i], &spec, map, NX_OPL_MAX_FRAGMENTS, disc->bdDeviceId, &extended);
        if (found < 0 || !separate_fragments(map, found, iso, iso_count) ||
            (i && !separate_fragments(map, found, slot[0]->frags, slot[0]->frag_count))) {
            nx_sonic_native_log("Shared PS2 virtual card slot %u unavailable\n", i + 1);
            return found < 0 ? found : -EINVAL;
        }
        slot[i]->active = 1;
        slot[i]->flags = spec.flags;
        slot[i]->cspec.PageSize = spec.cspec.PageSize;
        slot[i]->cspec.BlockSize = spec.cspec.BlockSize;
        slot[i]->cspec.CardSize = spec.cspec.CardSize;
        slot[i]->frag_count = found;
        memcpy(slot[i]->frags, map, found*sizeof(*map));
        if (extended) disc->hddIsLBA48 = 1;
    }
    return 0;
}

static int setup_disc(const char *path, int64_t bytes, uint32_t layer1, unsigned compatibility)
{
    struct nx_opl_fragment fragment[NX_OPL_MAX_FRAGMENTS] __attribute__((aligned(64)));
    char driver[8] = {0};
    int device = -1, extended;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -ENOENT;
    int iop_fd = ps2sdk_get_iop_fd(fd);
    int found = -1;
    if (iop_fd >= 0 && lseek64(fd, 0, SEEK_END) == bytes &&
        fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, driver, sizeof(driver)-1) >= 0 &&
        strcmp(driver, "ata") == 0 &&
        fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_DEVICE_NUMBER, NULL, 0, &device, sizeof(device)) >= 0 && device >= 0)
        found = fileXioIoctl2(iop_fd, USBMASS_IOCTL_GET_FRAGLIST, NULL, 0, fragment, sizeof(fragment));
    close(fd);
    if (found <= 0 || !nx_opl_fragment_map(fragment, found, (uint64_t)bytes, &extended)) return -EINVAL;

    memset(disc, 0, sizeof(*disc));
    disc->common.NumParts = 1;
    disc->common.media = SCECdPS2DVD;
    disc->common.layer1_start = layer1;
    disc->common.flags = ENABLE_POFF |
        ((compatibility & 1) ? IOPCORE_COMPAT_ACCU_READS : 0) |
        ((compatibility & 2) ? IOPCORE_COMPAT_ALT_READ : 0) |
        ((compatibility & 8) ? IOPCORE_COMPAT_0_SKIP_VIDEOS : 0) |
        ((compatibility & 16) ? IOPCORE_COMPAT_EMU_DVDDL : 0);
    disc->common.fakemodule_flags = (1 << 0) | (1 << 3) | (1 << 4) | (1 << 5);
    disc->fragfile[0].frag_count = found;
    disc->bdDeviceId = device;
    disc->hddIsLBA48 = fileXioDevctl("xhdd0:", ATA_IS_48BIT, NULL, 0, NULL, 0) > 0 || extended;
    memcpy(disc->frags, fragment, (size_t)found * sizeof(fragment[0]));
    return 0;
}

static size_t align_up(size_t value, size_t alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

/* The exact embedded OPL template has a 0x70 ROMDIR and 0x88 EXTINFO,
 * followed by the three empty files. Its missing final four bytes are zero. */
static struct payload build_ioprp(void)
{
    static const unsigned ids[] = {CDVDMAN, CDVDFSV, EESYNC};
    static const char names[][8] = {"CDVDMAN", "CDVDFSV", "EESYNC"};
    struct romdir_entry { char name[10]; uint16_t extinfo; uint32_t size; };
    struct payload base = files[TEMPLATE];
    const struct romdir_entry *original = (const void *)base.data;
    if (base.size != 0xf4 || original[1].size != 0x70 || original[2].size != 0x88 || original[6].name[0])
        return (struct payload){0};
    size_t length = 0x100;
    for (unsigned i = 0; i < 3; ++i) {
        if (memcmp(original[i+3].name, names[i], sizeof(names[i])) || original[i+3].size)
            return (struct payload){0};
        length += align_up(files[ids[i]].size, 16);
    }
    struct payload image = {calloc(1, length), length};
    if (!image.data) return image;
    memcpy(image.data, base.data, base.size);
    struct romdir_entry *entries = (void *)image.data;
    size_t at = 0x100;
    for (unsigned i = 0; i < 3; ++i) {
        struct payload module = files[ids[i]];
        entries[i+3].size = module.size;
        memcpy(image.data + at, module.data, module.size);
        at += align_up(module.size, 16);
    }
    return image;
}

static void setup_display(unsigned display)
{
#ifdef NX_OPL_PREVIEW_GSM
    /* The UI exposes this subset in the order of the pinned LUNA table. */
    static const unsigned indices[] = {8, 9, 10, 11, 12};
    if (!display) return;
    const LunaOplGsmPreset *preset = &lunaOplGsmPresets[indices[display-1]];
    OplGsmConfig *gsm = &config->GsmConfig;
    gsm->interlace = preset->interlace;
    gsm->mode = preset->mode;
    gsm->ffmd = preset->ffmd;
    gsm->display = preset->display;
    gsm->syncv = preset->syncv;
    gsm->smode2 = (preset->ffmd << 1) | preset->interlace;
    char romver[16] = {0};
    int fd = open("rom0:ROMVER", O_RDONLY);
    if (fd >= 0) {
        int length = read(fd, romver, sizeof(romver)-1);
        close(fd);
        if (length >= 14) {
            char version[5];
            memcpy(version, romver, 4);
            version[4] = 0;
            gsm->k576P_fix = strtoul(version, NULL, 10) < 210;
            gsm->kGsDxDyOffsetSupported = strtoul(romver+6, NULL, 10) > 20010608;
        }
    }
    config->EnableGSMOp = 1;
#else
    (void)display;
#endif
}

int nx_sonic_opl_launch(const char *path, const char *id, int64_t bytes, uint32_t layer1,
                       unsigned display, unsigned compatibility, int shared_card)
{
    if (!config || !disc || !nx_sonic_iso_size(path, bytes) || !nx_sonic_game_id(id) ||
        display >= NX_OPL_DISPLAY_COUNT || (compatibility & ~NX_OPL_COMPAT_MASK) ||
        (layer1 && (uint64_t)layer1 >= (uint64_t)bytes / 2048)) return -EINVAL;
    int error = setup_disc(path, bytes, layer1, compatibility);
    if (error) return error;
    if (shared_card && (error = setup_opl_card()) < 0) return error;
    struct payload ioprp = build_ioprp();
    if (!ioprp.data) return -EINVAL;

    static const unsigned id_table[] = {OPL_MODULE_ID_UDNL, OPL_MODULE_ID_IOPRP, OPL_MODULE_ID_IMGDRV, OPL_MODULE_ID_RESETSPU, OPL_MODULE_ID_MCEMU};
    struct payload storage[] = {files[UDNL], ioprp, files[IMGDRV], files[RESETSPU], files[MCEMU]};
    unsigned module_count = shared_card ? 5 : 4;
    OplModuleTable *table = (void *)MODULES_START;
    OplModule *modules = (void *)(MODULES_START + sizeof(*table));
    uintptr_t at = align_up((uintptr_t)(modules + module_count), 16);
    uintptr_t offset[5];
    for (unsigned i = 0; i < module_count; ++i) {
        offset[i] = at;
        at += align_up(storage[i].size, 16);
    }
    void *end = (void *)align_up(at, 64);
    if ((uintptr_t)end > MODULES_END) { free(ioprp.data); return -EFBIG; }
    memset(config, 0, sizeof(*config));
    config->magic[0] = OPL_ATA_CORE_MAGIC_0;
    config->magic[1] = OPL_ATA_CORE_MAGIC_1;
    strcpy(config->GameModeDesc, "BDM_ATA_MODE");
    strcpy(config->ExitPath, "Browser");
    strcpy(config->GameID, id);
    config->_CompatMask = compatibility | DISABLE_IGR | OPL_IOP_POFF;
    config->ModStorageStart = table;
    config->ModStorageEnd = end;
    GetOsdConfigParam(&config->CustomOSDConfigParam);
    setup_display(display);
    char boot_path[32];
    snprintf(boot_path, sizeof(boot_path), "cdrom0:\\%s;1", id);
    char *argv[] = {boot_path};
    void *entry = (void *)core->entry;
    error = patchKernel(entry, end, &config->eeloadCopy, &config->initUserMemory);
    if (error) { free(ioprp.data); return error; }

    memset((void *)CORE_START, 0, CLEAR_END - CORE_START);
    for (unsigned i = 0; i < module_count; ++i) {
        memcpy((void *)offset[i], storage[i].data, storage[i].size);
        modules[i].ptr = (void *)offset[i];
        modules[i].info = SET_OPL_MOD_ID(id_table[i]) | storage[i].size;
    }
    table->modules = modules;
    table->count = module_count;
    memcpy((void *)CORE_START, files[CORE].data + segment->offset, segment->filesz);
    nx_sonic_native_log("OPL: starting Sonic Heroes from ATA\n");
    fileXioExit();
    SifExitRpc();
    FlushCache(WRITEBACK_DCACHE);
    FlushCache(INVALIDATE_ICACHE);
    ExecPS2(entry, NULL, 1, argv);
    __builtin_trap();
}
