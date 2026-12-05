#define NEXUS_OPL_PREVIEW 1
#define NEXUS_LOGO_EFFECTS 1
#define main baseline_options_test
#include "test_list_options.c"
#undef main

static void choose_global(void *amx, const char *id, int caller)
{
    int *context = amx;
    context[AMX_CIP] = 0x2e10;
    context[AMX_FRAME] = 12000;
    context[AMX_STACK] = 11000;
    context[AMX_STACK_TOP] = sizeof(cells);
    cells[12000/4] = 12400;
    cells[12004/4] = 0xe180;
    cells[12404/4] = caller;
    literal(cells + (12400-132)/4, id);
    literal(cells + 2876/4, "link");
    literal(cells + 11200/4, "subgroup");
    loader_default_dom(amx, (int[]){16, 1, 2876, 11200, 64});
}

static void launch_expect_path(const char *token, const char *path)
{
    boot_path = path;
    boot_type = 2;
    boot_slot_writes = 0;
    expected_boot_token = token;
    int *amx = main_amx;
    view.library_page = 1;
    amx[AMX_STACK] = 8192;
    amx[AMX_STACK_TOP] = sizeof(cells);
    amx[AMX_CIP] = 0x1426c;
    assert(collection_sonic_path(amx, (int[]){12, 0, 8192, 0}) == 2);
    amx[AMX_CIP] = 0x1490c;
    assert(collection_sonic_commit(amx, (int[]){4, 3}) == 17);
    assert(boot_count == (token ? 4 : 3) && boot_slot_writes == !!token);
}

static void launch_expect(const char *token)
{
    launch_expect_path(token, "hdd0:PP.NEXUS.SLUS_207.18:PATINFO");
}

static void check_menu_back(int *amx)
{
    const int retgroup[] = {12, 1, 304, 11200};
    const int retitem[] = {12, 1, 316, 11328};
    amx[AMX_FRAME] = 12000;
    amx[AMX_STACK] = 11000;
    amx[AMX_STACK_TOP] = sizeof(cells);
    int *frame = cells+12000/4;
    frame[1] = 0xde6c;
    frame[3] = 11000;
    frame[4] = 11200;
    frame[5] = 11328;
    literal(cells+11328/4, "NEXUS-LOGO-OG");
    static const char *const returns[][2] = {
        {"NEXUS-LOGO-PICKER", "NEXUS-CUSTOMIZE"},
        {"NEXUS-DEFAULT-LOADER", "GROUP-UTILITY"},
        {"NEXUS-CARD-DEFAULT", "NEXUS-DEFAULT-LOADER"},
        {"NEXUS-APP-STATUS-OPL", "NEXUS-CHANNEL-APPS"},
        {"NEXUS-APP-STATUS-WLE", "NEXUS-CHANNEL-APPS"},
        {"NEXUS-APP-STATUS-SMS", "NEXUS-CHANNEL-APPS"},
    };
    for (unsigned i = 0; i < sizeof(returns)/sizeof(returns[0]); ++i) {
        literal(cells+11200/4, returns[i][0]);
        literal(cells+11000/4, returns[i][1]);
        amx[AMX_CIP] = 0x23f0;
        collection_dom_set_data(amx, retgroup);
        amx[AMX_CIP] = 0x2420;
        collection_dom_set_data(amx, retitem);
        assert(!dom_sets);
    }
    literal(cells+11000/4, "NEXUS-LOGO-PICKER");
    literal(cells+11200/4, "NEXUS-CUSTOMIZE");
    amx[AMX_CIP] = 0x23f0;
    collection_dom_set_data(amx, retgroup);
    amx[AMX_CIP] = 0x2420;
    collection_dom_set_data(amx, retitem);
    assert(dom_sets == 2); /* Entering Logo still assigns its Back route. */
    literal(cells+11200/4, "NEXUS-LOGO-PICKER");
    literal(cells+11000/4, "NEXUS-CUSTOMIZE");
    frame[1] = 0xde70;
    collection_dom_set_data(amx, retitem);
    assert(dom_sets == 3);
    frame[1] = 0xde6c;
    amx[AMX_CIP] = 0x23f0;
    collection_dom_set_data(amx, retitem);
    assert(dom_sets == 4);
}

int main(void)
{
    int *memory = mmap(0, 4096, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT, -1, 0);
    assert(memory != MAP_FAILED && (uintptr_t)memory <= UINT32_MAX);
    main_amx = memory+64;
    int *top_amx = memory+96;
    ((int *)main_amx)[0] = (int)(uintptr_t)memory;
    ((int *)main_amx)[1] = 77;
    top_amx[0] = (int)(uintptr_t)(memory+16);
    memory[19] = 2644;
    memory[20] = 64976;
    check_menu_back(top_amx);

    assert(settings_default_core() == SETTINGS_CORE_OPL);
    memcpy(default_record, "NXD1\x03", 5);
    default_bytes = 5;
    assert(settings_default_core() == SETTINGS_CORE_OPL);
    default_bytes = 0;
    choose_global(top_amx, "NEXUS-DEFAULT-OPL", 0xef18);
    assert(!default_bytes);
    choose_global(top_amx, "NEXUS-DEFAULT-NEUTRINO", 0x7cfc);
    assert(default_bytes == 5 && settings_default_core() == SETTINGS_CORE_NEUTRINO);
    choose_global(top_amx, "NEXUS-DEFAULT-OPL", 0x7cfc);
    assert(default_bytes == 5 && settings_default_core() == SETTINGS_CORE_OPL);
    literal(cells+688, "label");
    literal(cells+2752, "OPL");
    loader_default_dom(top_amx, (int[]){16, 1, 2752, 11008, 32});
    assert(entry_file(top_amx, 11008, "OPL *"));
    fail_rename = 1;
    choose_global(top_amx, "NEXUS-DEFAULT-NEUTRINO", 0x5cf0);
    assert(entry_file(top_amx, 11200, "disable") && settings_default_core() == SETTINGS_CORE_OPL);
    fail_rename = 0;

    initialize();
    registered_title = 2;
    memcpy(saved_record, "NXGS\1\0\2\x04", 8);
    saved_bytes = 8;
    open_options();
    options.cursor = SETTINGS_OPTION;
    options_frame(main_amx, CONFIRM, 4096, cells+1024);
    assert(settings.page == SETTINGS_MAIN && settings_uses_opl());
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.page == SETTINGS_DISPLAY && settings.cursor == 0);
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.value.display == 2 && settings.value.opl_display == 1 && saved_bytes == 13);
    press_settings(CANCEL); press_settings(DOWN); press_settings(CONFIRM);
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.value.compatibility == 4 && settings.value.opl_compatibility == 1);
    launch_expect("NX2101");

    int checked, disabled;
    assert(settings_row_count() == 7 && !strcmp(settings_row_name(3, &checked, &disabled), "Mode 3 - Unhook Syscalls"));
    settings.cursor = 3;
    press_settings(CONFIRM);
    launch_expect("NX2105");
    settings.cursor = 6;
    press_settings(CONFIRM);
    assert(settings.value.disable_return && settings.value.opl_compatibility == 5);
    launch_expect("NX2145");
    press_settings(CONFIRM);
    settings.cursor = 3;
    press_settings(CONFIRM);
    launch_expect("NX2101");

    press_settings(CANCEL); press_settings(UP); press_settings(UP); press_settings(CONFIRM);
    assert(settings.page == SETTINGS_CORE && settings.cursor == 0);
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.value.core == SETTINGS_CORE_NEUTRINO && !settings_uses_opl());
    launch_expect("NX1204");
    settings.page = SETTINGS_COMPAT;
    assert(settings_row_count() == 6 && !strcmp(settings_row_name(5, &checked, &disabled), "Mode 7 - Fix Game Buffer Overrun"));
    settings.cursor = 5;
    press_settings(CONFIRM);
    launch_expect("NX1214");
    press_settings(CONFIRM);
    settings.page = SETTINGS_CORE;
    settings.cursor = SETTINGS_CORE_NEUTRINO;
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.value.core == SETTINGS_CORE_OPL && settings_uses_opl());
    choose_global(top_amx, "NEXUS-DEFAULT-NEUTRINO", 0x5cf0);
    assert(settings_default_core() == SETTINGS_CORE_NEUTRINO);
    launch_expect("NX2101");
    struct game_preferences restored;
    assert(settings_load(settings.path, &restored) && restored.core == SETTINGS_CORE_OPL &&
           restored.display == 2 && restored.compatibility == 4 && restored.opl_display == 1 && restored.opl_compatibility == 1);
    assert(settings_effective_core(restored.core, SETTINGS_CORE_OPL, 0) == SETTINGS_CORE_NEUTRINO);
    assert(settings_default_card() == CARD_PHYSICAL);
    choose_global(top_amx, "NEXUS-CARD-SHARED", 0x7cfc);
    assert(settings_default_card() == CARD_SHARED);
    launch_expect("NX4101");
    press_settings(CANCEL);
    press_settings(DOWN); press_settings(DOWN); press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.page == SETTINGS_CARD && settings.cursor == CARD_DEFAULT);
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.value.card == CARD_PHYSICAL);
    launch_expect("NX2101");
    press_settings(DOWN); press_settings(CONFIRM);
    assert(settings.value.card == CARD_SHARED);
    choose_global(top_amx, "NEXUS-CARD-PHYSICAL", 0x5cf0);
    assert(settings_default_card() == CARD_PHYSICAL);
    launch_expect("NX4101");
    assert(settings_default_logo() == SETTINGS_LOGO_ON);
    choose_global(top_amx, "NEXUS-PS2LOGO-OFF", 0x5cf0);
    assert(settings_default_logo() == SETTINGS_LOGO_OFF);
    launch_expect("NX4181");
    press_settings(CANCEL);
    settings.cursor = SETTINGS_LOGO_ROW;
    press_settings(CONFIRM);
    assert(settings.page == SETTINGS_LOGO && settings.cursor == SETTINGS_LOGO_DEFAULT);
    press_settings(DOWN); press_settings(CONFIRM);
    launch_expect("NX4101");
    press_settings(DOWN); press_settings(CONFIRM);
    choose_global(top_amx, "NEXUS-PS2LOGO-ON", 0x7cfc);
    launch_expect("NX4181");
    press_settings(UP); press_settings(UP); press_settings(CONFIRM);
    launch_expect("NX4101");
    press_settings(CANCEL);
    settings.cursor = 3;
    press_settings(UP); press_settings(UP); press_settings(UP); press_settings(CONFIRM);
    press_settings(UP); press_settings(CONFIRM);
    launch_expect("NX3204");
    launch_expect_path("NX3204", "hdd0:PP.NEXUS.SCUS_973.99:PATINFO");
    assert(!strcmp(last_title_path, "/opt0/bn/nexus/game-settings/PP.NEXUS.SCUS_973.99"));
    boot_packed = 1;
    launch_expect_path("NX3204", "hdd0:PP.NEXUS.PREVIEW.SLUS_203.12:PATINFO");
    assert(!strcmp(last_title_path, "/opt0/bn/nexus/game-settings/PP.NEXUS.PREVIEW.SLUS_203.12"));
    boot_packed = 0;
    launch_expect_path(NULL, "hdd0:PP.OTHER.SCUS_973.99:PATINFO");
    launch_expect_path(NULL, "hdd0:PP.NEXUS.BAD/../TITLE:PATINFO");
    launch_expect_path(NULL, "hdd0:PP.NEXUS.AAAAAAAAAAAAAAAAAAAAAAAAAAAAA:PATINFO");
    initialize();
    literal(options.url, "pfs:/PP.NEXUS.PREVIEW.SLUS_203.12");
    assert(settings_open(main_amx, 0, 1, 4096, cells+1024));
    assert(settings.page == SETTINGS_MAIN && settings.opl_available);
    assert(!strcmp(settings.path, "/opt0/bn/nexus/game-settings/PP.NEXUS.PREVIEW.SLUS_203.12"));
    char first_path[SETTINGS_PATH_BYTES];
    memcpy(first_path, settings.path, sizeof(first_path));
    settings_close(main_amx,0,4096,cells+1024);
    literal(options.url, "pfs:/PP.NEXUS.PREVIEW.SCUS_973.99");
    assert(settings_open(main_amx, 0, 0, 4096, cells+1024));
    assert(settings.page == SETTINGS_MAIN && settings.opl_available && strcmp(first_path,settings.path));
    int *foreground = memory+160;
    foreground[3] = 1180; foreground[4] = 21448;
    int *fg_amx = memory+192;
    fg_amx[0] = (int)(uintptr_t)foreground; fg_amx[1] = 77;
    logo_bind(fg_amx,(int[]){16,900,-17,0,-1});
    assert(logo_state.script == fg_amx && logo_state.object == 900);
    assert(logo_preference() == LOGO_BOTH);
    now = 0; logo_frame(fg_amx);
    assert(logo_state.frame == 34 && logo_crops == 1 && logo_crop[0] == 0 && logo_crop[1] == 17*(32.0f/800));
    logo_frame(fg_amx); assert(logo_crops == 1);
    now = 7; logo_frame(fg_amx);
    assert(logo_state.frame == 35 && logo_crops == 2 && logo_crop[0] == .5f);
    assert(logo_crop[2] == 175.0f/512 && logo_crop[3] == 32.0f/800);
    choose_global(top_amx,"NEXUS-LOGO-OG",0x5cf0);
    assert(logo_bytes == 5 && logo_preference() == LOGO_OG);
    logo_frame(fg_amx); assert(logo_state.frame == 0 && logo_crop[0] == 0 && logo_crop[1] == 0);
    logo_state.loaded = 0; assert(logo_preference() == LOGO_OG);
    fail_rename = 1;
    choose_global(top_amx,"NEXUS-LOGO-GLOW",0x5cf0);
    assert(logo_preference() == LOGO_OG && logo_record[4] == LOGO_OG);
    fail_rename = 0;
    choose_global(top_amx,"NEXUS-LOGO-BOTH",0x7cfc);
    assert(logo_preference() == LOGO_BOTH);
    for (unsigned tick = 0; tick < 2400; ++tick) {
        assert(logo_atlas_frame(LOGO_OG,tick) == 0);
        int shimmer = logo_atlas_frame(LOGO_SHIMMER,tick);
        assert(shimmer == 1 || (shimmer >= 18 && shimmer <= 33));
        int glow = logo_atlas_frame(LOGO_GLOW,tick);
        assert(glow >= 2 && glow <= 17);
        int both = logo_atlas_frame(LOGO_BOTH,tick);
        assert((both >= 2 && both <= 17) || (both >= 34 && both <= 49));
    }
    int crops = logo_crops;
    logo_frame(main_amx); assert(logo_crops == crops);
    fg_amx[1] = 99; logo_frame(fg_amx);
    assert(!logo_state.object && logo_crops == crops);
    assert(munmap(memory, 4096) == 0);
    puts("Signed Default menu selection, legacy save migration, both core overrides, and independent settings pass.");
}
