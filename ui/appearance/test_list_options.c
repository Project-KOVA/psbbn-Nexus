#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#define TEST_GAME_SETTINGS_IO
#define NEXUS_OEM_GAME_SETTINGS 1
#include "collection_modes.c"

static int cells[4096], next_id = 700, selected = 9, changed_key, mask = 15;
static int native_choice, attaches, destroys, decodes, camera_writes, dead_object;
static int stock_popup;
static int requested_disc;
static int title_duration;
static const char *accent_link;
static int focus_texture[1024], color_args[9];
static unsigned color_entry;
static int selector_target, selector_recipient, receive_result, empty_focus_rect;
static int dom_sets;
static int jacket_exists;
static int decoder_status;
static char decoded_uri[80];
static int registered_title, popup_flags[20], writes, fail_rename, saved_bytes, io_offset;
static int ps1_snapshot_capable, ps1_group = 2;
static const char mock_ps1_choice[] = "/opt0/bn/nexus/library/ps1/choice-000000000000000a";
static int ps1_choice = -1, ps1_default_choice = -1;
static unsigned char saved_record[13], temp_record[14], default_record[6], card_record[6], ps2_logo_record[6];
static int ps2_logo_bytes;
static int default_bytes, card_bytes;
static unsigned char logo_record[5];
static int logo_bytes, logo_crops;
static int logo_texture_writes, logo_last_texture, logo_scale_writes;
static int og_loads, og_result = 42;
static int glow_loads, glow_fail = -1;
static float logo_crop[4];
static int boot_type, boot_count, boot_slot_writes;
static const char *boot_path;
static char last_title_path[SETTINGS_PATH_BYTES];
static int boot_packed;
static int library_worker_result, library_des_size=8, library_des_fail;
static const char *expected_library_settings;
static const char *library_receipt;
static int library_receipt_offset;
static int library_refresh_calls, ps1_refresh_calls, jacket_refresh_calls, ps1_refresh_result;
static const char *expected_boot_token = "NX122d";
#ifdef TEST_ASYNC_GAME_SETTINGS
static int save_fork_result, save_wait_result, save_exit_status, save_forks, save_waits;
#endif
static float xy[1024][2];
static int parents[1024], visible[1024], children_visible[1024];
static char label_text[1024][64];
static unsigned now;
static void *main_amx, *popup_amx, *menu_amx, *other_amx;

unsigned collection_ticks(void) { return now; }
int collection_settings_syscall(unsigned call, uintptr_t a, uintptr_t b, uintptr_t c)
{
    const char *path = (const char *)a;
    switch (call) {
    case 4085:
        assert(!strcmp(path, "/opt0/bn/nexus/appearance/state/accents"));
        if (!accent_link) return -2;
        assert(strlen(accent_link) < c);
        memcpy((void *)b, accent_link, strlen(accent_link));
        return strlen(accent_link);
#ifdef TEST_ASYNC_GAME_SETTINGS
    case 4002:
        assert(!a && !b && !c);
        ++save_forks;
        return save_fork_result;
    case 4007:
        assert(a == 42 && c == 1);
        *(int *)b = save_exit_status;
        ++save_waits;
        return save_wait_result;
#endif
    case 4033:
        assert((!strcmp(path,NX_JACKET_CACHE "/current/SLUS_207.18.png") ||
                !strcmp(path,"/opt0/bn/nexus/library/ps1/art/000000000000000a/jkt_001.png")) && !b && !c);
        return jacket_exists ? 0 : -2;
    case 4005:
        if (!strcmp(path, favorites_path)) return -2;
        if (!strcmp(path,"/opt0/bn/nexus/library/ps1/group-000000000000000a")) return ps1_group ? 11 : -2;
        if (!strcmp(path,"/opt0/bn/nexus/library/ps1/capabilities")) return ps1_snapshot_capable ? 12 : -2;
        if (!strcmp(path, mock_ps1_choice)) return ps1_choice < 0 ? -2 : 13;
        if (!strcmp(path, settings_ps1_default_path)) return ps1_default_choice < 0 ? -2 : 14;
        if ((!strncmp(path, mock_ps1_choice, sizeof(mock_ps1_choice)-1) && path[sizeof(mock_ps1_choice)-1] == '.') ||
            (!strncmp(path, settings_ps1_default_path, sizeof(settings_ps1_default_path)-1) &&
             path[sizeof(settings_ps1_default_path)-1] == '.')) {
            assert(b == 0x501 && c == 0600);
            io_offset = 0;
            return 4;
        }
        if (!strcmp(path,"/opt0/bn/nexus/library/ps1/card-000000000000000a")) {
            assert(!b);
            io_offset = 0;
            return 3;
        }
        if (!strncmp(path,"/opt0/bn/nexus/library/ps1/card-000000000000000a.",
                     sizeof("/opt0/bn/nexus/library/ps1/card-000000000000000a.")-1)) {
            assert(b == 0x501 && c == 0600);
            io_offset = 0;
            return 4;
        }
        if (!strcmp(path,"/opt0/bn/nexus/library/ps1/set-000000000000000a")) return -2;
        if (!strcmp(path,"/opt0/bn/nexus/library/ps1/set-choice")) return 10;
        if (!strcmp(path,"/opt0/bn/nexus/library/launch") || !strcmp(path,"/opt0/bn/nexus/library/ps1/launch")) {
            library_receipt_offset=0;
            return library_receipt?9:-2;
        }
        if (!strcmp(path, logo_state_path)) {
            assert(!b);
            io_offset = 0;
            return logo_bytes ? 7 : -2;
        }
        if (!strcmp(path, settings_default_path)) {
            assert(!b);
            io_offset = 0;
            return default_bytes ? 5 : -2;
        }
        if (!strcmp(path, settings_card_path)) {
            assert(!b);
            io_offset = 0;
            return card_bytes ? 6 : -2;
        }
        if (!strcmp(path, settings_logo_path)) {
            assert(!b);
            io_offset = 0;
            return ps2_logo_bytes ? 8 : -2;
        }
        assert(!strncmp(path,"/opt0/bn/nexus/game-settings/PP.NEXUS.",sizeof("/opt0/bn/nexus/game-settings/PP.NEXUS.")-1) ||
               !strncmp(path, settings_default_path, sizeof(settings_default_path)-1) ||
               !strncmp(path, settings_card_path, sizeof(settings_card_path)-1) ||
               !strncmp(path, settings_logo_path, sizeof(settings_logo_path)-1) ||
               !strncmp(path, logo_state_path, sizeof(logo_state_path)-1));
        io_offset = 0;
        if (!b && !strncmp(path, "/opt0/bn/nexus/game-settings/PP.NEXUS.", 35))
            strcpy(last_title_path, path);
        if (!b) return saved_bytes ? 3 : -2;
        assert(b == 0x501 && c == 0600);
        return 4;
    case 4003: {
        if (a == 11) { assert(c == 1); *(unsigned char *)b = ps1_group; return 1; }
        if (a == 12) {
            if (c == 1) return 0;
            assert(c == 71);
            memcpy((void *)b, "NXP6\n", 5);
            memset((char *)b + 5, 'a', 64);
            ((char *)b)[69] = '\n';
            return 70;
        }
        if (a == 13 || a == 14) {
            if (c == 1) return 0;
            assert(c == 6);
            memcpy((void *)b, "NXPC", 4);
            ((char *)b)[4] = a == 13 ? ps1_choice : ps1_default_choice;
            return 5;
        }
        if (a == 10) {
            struct nx_ps1_set_choice reply = {.uri="pfs:/PP.NEXUS.P000000000000000a",
                .count=2, .member={"Disc 1", "Disc 2"}};
            assert(c == sizeof(reply));
            memcpy((void *)b, &reply, sizeof(reply));
            return sizeof(reply);
        }
        if (a==9) {
            if (!library_receipt) return -5;
            unsigned count=(unsigned)strlen(library_receipt)+1-library_receipt_offset;
            if (count>c)count=c;
            memcpy((void *)b,library_receipt+library_receipt_offset,count);
            library_receipt_offset+=count;return count;
        }
        int count = (a == 8 ? ps2_logo_bytes : a == 7 ? logo_bytes : a == 5 ? default_bytes : a == 6 ? card_bytes : saved_bytes)-io_offset;
        if (count > 3) count = 3;
        assert((a == 3 || a == 5 || a == 6 || a == 7 || a == 8) && (unsigned)count <= c);
        memcpy((void *)b, (a == 8 ? ps2_logo_record : a == 7 ? logo_record : a == 5 ? default_record : a == 6 ? card_record : saved_record)+io_offset, count); io_offset += count;
        return count;
    }
    case 4004:
        assert(a == 4 && io_offset+c <= sizeof(temp_record));
        memcpy(temp_record+io_offset, (const void *)b, c); io_offset += c;
        return c;
    case 4006:
    case 4010:
    case 4118: return 0;
    case 4020: return 19;
    case 4038:
        if (fail_rename) return -5;
        if (!strcmp((const char *)b, logo_state_path)) {
            assert(io_offset == sizeof(logo_record));
            memcpy(logo_record,temp_record,io_offset);
            logo_bytes = io_offset;
        } else if (!strcmp((const char *)b, settings_default_path)) {
            assert(io_offset <= (int)sizeof(default_record));
            memcpy(default_record, temp_record, io_offset);
            default_bytes = io_offset;
        } else if (!strcmp((const char *)b, settings_card_path)) {
            assert(io_offset <= (int)sizeof(card_record));
            memcpy(card_record, temp_record, io_offset);
            card_bytes = io_offset;
        } else if (!strcmp((const char *)b, settings_logo_path)) {
            assert(io_offset == 5);
            memcpy(ps2_logo_record, temp_record, io_offset);
            ps2_logo_bytes = io_offset;
        } else if (!strcmp((const char *)b, mock_ps1_choice) || !strcmp((const char *)b, settings_ps1_default_path)) {
            assert(io_offset == 5 && !memcmp(temp_record, "NXPC", 4));
            if (!strcmp((const char *)b, mock_ps1_choice)) ps1_choice = temp_record[4];
            else ps1_default_choice = temp_record[4];
        } else {
            assert(io_offset <= (int)sizeof(saved_record));
            memcpy(saved_record, temp_record, io_offset);
            saved_bytes = io_offset;
        }
        ++writes;
        return 0;
    }
    assert(!"Unexpected settings I/O");
    return -1;
}

int guest_call(uint32_t entry, void *amx, uintptr_t a1, uintptr_t a2, uintptr_t a3)
{
    if (entry == 0x5b29e8) {
        assert(!a1 && !a2 && !a3);
        if (!strcmp(amx, "/opt0/bn/nexus/appearance/settings-focus-green.tm2")) return 51;
        if (!strcmp(amx, "/opt0/bn/nexus/appearance/settings-focus-amber.tm2")) return 52;
        if (!strcmp(amx, "/opt0/bn/nexus/appearance/settings-focus-red.tm2")) return -1;
        if (!strcmp(amx,"/opt0/bn/nexus/logo/og.tm2")) { ++og_loads; return og_result; }
        const char prefix[] = "/opt0/bn/nexus/logo/glow";
        assert(!strncmp(amx,prefix,sizeof(prefix)-1));
        const char *tail = (const char *)amx+sizeof(prefix)-1;
        assert(tail[0] >= '0' && tail[0] <= '1' && tail[1] >= '0' && tail[1] <= '9' && !strcmp(tail+2,".tm2"));
        int frame = (tail[0]-'0')*10+tail[1]-'0';
        assert(frame < 16); ++glow_loads;
        return frame == glow_fail ? 0 : 100+frame;
    }
    const int *a = (void *)a1;
    if (entry==0x911ba0) {
        if (!strcmp(amx,"/opt0/bn/nexus/library/ps1/worker shared-card")) return 0;
        if (!strcmp(amx,"/opt0/bn/nexus/library/ps1/worker launch pfs:/PP.NEXUS.P000000000000000a 2")) {
            requested_disc = 2;
            return 1;
        }
        if (!strcmp(amx,"/opt0/bn/nexus/library/ps1/worker sets pfs:/PP.NEXUS.P000000000000000a"))
            return 0;
        if(!strcmp(amx,"/opt0/bn/nexus/library/ps1/worker refresh")) {
            ++ps1_refresh_calls;return ps1_refresh_result;
        }
        if(!strcmp(amx,"/opt0/bn/nexus/library/worker refresh")) {
            ++library_refresh_calls;return library_worker_result;
        }
        if(!strcmp(amx,NX_JACKET_WORKER)){++jacket_refresh_calls;return 0;}
        assert(!strncmp(amx,"/opt0/bn/nexus/library/worker launch pfs:/PP.NEXUS.L",48) ||
               !strcmp(amx,"/opt0/bn/nexus/library/ps1/worker launch pfs:/PP.NEXUS.P000000000000000a"));
        if (expected_library_settings) {
            const char *settings = strrchr(amx, ' ');
            assert(settings && !strcmp(settings + 1, expected_library_settings));
        }
        return library_worker_result;
    }
    if(entry==XML_LOAD_START) {
        assert(entry_file(amx,a[1],"file:/opt0/bn/script/game/game.xml"));return 73;
    }
    if (entry == SONIC_BOOT_PATH) {
        if(!strcmp(boot_path,"hdd0:PP.NEXUS.PSX:PATINFO")) {
            char selected[64];
            assert(library_cells(amx,a[1],selected,sizeof(selected))&&!strcmp(selected,"pfs:/PP.NEXUS.PSX"));
        }
        literal(cells + a[2]/4, boot_path);
        if (boot_packed) {
            unsigned n = (unsigned)strlen(boot_path);
            int *out = cells+a[2]/4;
            memset(out, 0, (n/4+1)*sizeof(*out));
            for (unsigned i = 0; i < n; ++i)
                out[i/4] |= (unsigned)(unsigned char)boot_path[i] << ((3-i%4)*8);
        }
        return boot_type;
    }
    if (entry == SONIC_BOOT_DES) {
        assert(!strcmp(amx, expected_boot_token));
        if (library_des_fail)return -1;
        if (library_des_size>8) {
            memset((void *)a1,0x55,library_des_size);return library_des_size;
        }
        memcpy((void *)a1, (unsigned char[]){4,3,2,1,8,7,6,5,0}, 9);
        return 8;
    }
    if (entry == SONIC_SET_SLOT) {
        if(library_des_size>8) {
            int *encoded=cells+a[2]/4;unsigned length=0;
            while(encoded[length])length++;
            assert(length<=248&&!(length%4));++boot_slot_writes;return 0;
        }
        int expected[13];
        literal(expected, "NDVQONHTOjt=");
        assert(a[1] == 3 && !memcmp(cells + a[2]/4, expected, sizeof(expected)));
        ++boot_slot_writes;
        return 0;
    }
    if (entry == SONIC_COMMIT) { boot_count = a[1]; return 17; }
    if (entry == SELF) return ((int *)amx)[1];
    if (entry == SCENE) return 77;
    if (entry == VALID) return a[1] > 0 && a[1] != dead_object;
    if (entry == GET_OBJECT)
        return (uintptr_t)amx == 800 || (stock_popup && (uintptr_t)amx == (unsigned)stock_popup) ?
            (int)(uintptr_t)popup_flags : 0;
    if (entry == AMX_ALLOT) { *(int *)a2 = 4096; *(int **)a3 = cells+1024; return 0; }
    if (entry == AMX_RELEASE) return 0;
    if (entry == AMX_GET_ADDR) { assert(a1 < sizeof cells && a1%4 == 0); *(int **)a2 = cells+a1/4; return 0; }
    if (entry == GET_SYSTEM) return mask;
    if (entry == DOM_SET_DATA) { ++dom_sets; return 0; }
    if (entry == PAD_STATE) return 0;
    if (entry == RECV_MESSAGE) return receive_result;
    if (entry == SET_SYSTEM) { mask = a[2]; return 0; }
    if (entry == GET_PUBVAR) return a[1] == 801 || a[1] == 802 ? native_choice : selected;
    if (entry == FIND_MESSAGE) return 1;
    if (entry == APPEARANCE_ANIM_COLOR || entry == ANIM_COLOR ||
        entry == SET_COLOR || entry == APPEARANCE_SET_COLOR) {
        color_entry = entry;
        assert(a[0] == 20 || a[0] == 32);
        memcpy(color_args, a, a[0] + 4);
        if (a[0] == 32) { title_duration = a[6]; return 17; }
        return 0;
    }
    if (entry == GET_TITLE_DATA) {
        int *out = cells+a[3]/4;
        if (!a[2]) out[0] = a[1]+100+changed_key;
        else {
            char value[64];
            const char *format = a[2] == 4 ? "Title %d" : "pfs:/PP.TEST.%d";
            if (registered_title == 4 && a[2] != 4) {
                literal(out, "pfs:/PP.NEXUS.P000000000000000a");
                return 0;
            }
#ifdef TEST_ASYNC_GAME_SETTINGS
            if (registered_title == 3 && a[2] != 4) {
                literal(out, "pfs:/PP.NEXUS.L000000000000000a");
                return 0;
            }
#endif
            if (registered_title && a[2] != 4)
                format = a[2] == RESOURCE_COLUMN ? "pfs:/PP.NEXUS.SLUS_207.%02d/res" : "pfs:/PP.NEXUS.SLUS_207.%02d";
            snprintf(value, sizeof value, format, registered_title == 2 ? 18 : a[1]);
            literal(out, value);
        }
        return 0;
    }
    if (entry == CREATE_LABEL || entry == CREATE_NULL || entry == CREATE_PLANE) {
        int id = ++next_id;
        assert(id < 1024);
        parents[id] = a[1]; visible[id] = children_visible[id] = 1;
        return id;
    }
    if (entry == SET_OPTION_TEXT) {
        int *value = cells+a[3]/4;
        for (int i = 0; i < 63; ++i) {
            label_text[a[1]][i] = value[i];
            if (!value[i]) break;
        }
        return 0;
    }
    if (entry == DISP_2D) return 5;
    if (entry == GET_OPTION_PACKET) {
        assert(a[0] == 16 && a[2] == option("RECT") && a[4] == 5);
        int *rect = cells+a[3]/4;
        rect[0] = 1;
        rect[3] = empty_focus_rect ? 0 : 80;
        rect[4] = 18;
        return 0;
    }
    if (entry == FONT_ID) return 1;
    if (entry == IMG_RESOURCE) { assert(a[1] == 10 || a[1] == 27); return a[1] == 27 ? -17 : 31; }
    if (entry == SET_TEXTURE && a[1] == 900) {
        ++logo_texture_writes; logo_last_texture = a[2]; return 0;
    }
    if (entry == SET_TEXTURE) { focus_texture[a[1]] = a[2]; return 0; }
    if (entry == SET_SCALE && a[1] == 900) { ++logo_scale_writes; return 0; }
    if (entry == SET_OPTION_FLOAT) {
        assert(a[0] == 24 && a[2] == option("CROP"));
        union { int i; float f; } value = {a[3]};
        logo_crop[0] = value.f;
        for (int i = 1; i < 4; ++i) {
            value.i = cells[a[3+i]/4];
            logo_crop[i] = value.f;
        }
        ++logo_crops;
        return 0;
    }
    if (entry == SEND_MESSAGE) {
        if (a[2] == option("FOC0")) {
            assert(a[4] == option("LABL") && a[3] > 0);
            selector_recipient = a[1];
            selector_target = a[3];
        }
        if (a[2] == option("FOC1")) assert(a[3] == real(60) && a[4] == real(60) && a[5] == real(150) && a[6] == 1);
        return 0;
    }
    if (entry == GET_POSITION) {
        cells[a[2]/4] = a[1] == 10 ? real(100) : 0;
        cells[a[3]/4] = cells[a[4]/4] = 0;
        return 0;
    }
    if (entry == SET_POSITION) {
        union { int i; float f; } x={a[2]}, y={a[3]};
        assert(a[1] > 0 && a[1] < 1024);
        xy[a[1]][0] = x.f; xy[a[1]][1] = y.f;
        if (a[1] == 10 || a[1] == 11) ++camera_writes;
        return 0;
    }
    if (entry == ATTACH_SCRIPT) { ++attaches; return 0; }
    if (entry == DESTROY) { ++destroys; return 0; }
    if (entry == FILE_LSTAT) { jacket_cells(cells+a[1]/4,80,decoded_uri); return 0; }
    if (entry == IMG_START) { jacket_cells(cells+a[1]/4,80,decoded_uri); ++decodes; return 0; }
    if (entry == IMG_SYNC) return decoder_status;
    if (entry == IMG_RELEASE) { ++decodes; return 0; }
    if (entry == SHOW || entry == HIDE) visible[a[1]] = entry == SHOW;
    if (entry == SHOW_CHILDREN || entry == HIDE_CHILDREN) children_visible[a[1]] = entry == SHOW_CHILDREN;
    if ((entry == SHOW || entry == HIDE || entry == SHOW_CHILDREN || entry == HIDE_CHILDREN) &&
        (a[1] == 800 || (stock_popup && a[1] == stock_popup))) {
        popup_flags[entry == SHOW_CHILDREN || entry == HIDE_CHILDREN ? 16 : 15] = entry == SHOW || entry == SHOW_CHILDREN;
        return 0;
    }
    if (entry == SHOW || entry == HIDE || entry == SHOW_CHILDREN || entry == HIDE_CHILDREN ||
        entry == SET_OPTION_INT || entry == SET_OPTION_TEXT || entry == SET_COLOR || entry == SET_TEXTURE || entry == SET_SCALE)
        return 0;
    fprintf(stderr, "Unexpected options native: %x\n", entry);
    assert(!"Unexpected options native");
    return 0;
}

static void initialize(void)
{
    memset(&view, 0, sizeof view); options_reset(); selector_reset(); settings_reset();
    view.script = main_amx; view.owner = 77; view.album = 105; view.category = 99;
    view.phase = LIST; view.list = view.eligible = 1;
    view.count = view.catalog_count = 15; view.selected = 9; view.window_start = 5;
    view.root = 600; view.glow = 612; view.counter = 615;
    view.cover = 613; view.cover_tex = 31;
    view.camera = 10; view.target = 11;
    for (int i=0;i<ROWS;++i) view.rows[i] = 580+i;
    mask = 15; now = 0; changed_key = 0;
}

static void check_list_launch(void)
{
    initialize();
    int *main = main_amx, *album = other_amx;
    const int pad[] = {20, 0, 4, 8, 12, -1};
    const int message[] = {20, 64, 68, 72, 76, 80};
    const int dialog_parent[] = {4, 5}; /* DISP_2D */
    album[1] = view.focus = view.album;
    visible[view.root] = 1;
    text_selector.object = view.glow;
    visible[view.glow] = 1;
    cells[0] = cells[1] = CONFIRM;
    collection_pad(album, pad);
    assert(cells[0] == CONFIRM && cells[1] == CONFIRM && view.phase == LIST);

    receive_result = 1;
    main[AMX_CIP] = 0x8a0c;
    cells[16] = option("PUSH");
    cells[18] = option("RRGT");
    collection_receive(main, message);
    assert(view.launching && visible[view.root] && view.selected == 9 && view.cover_tex == 31);
    assert(!visible[view.glow]);
    main[AMX_CIP] = 0x47c4;
    int carousel_root = collection_null(main, dialog_parent);
    collection_show(main, (int[]){4, carousel_root});
    collection_show_children(main, (int[]){4, carousel_root});
    assert(!visible[carousel_root] && !children_visible[carousel_root]);
    const unsigned dialog_sites[] = {0x14994, 0x14bbc, 0x14d80};
    for (unsigned i = 0; i < sizeof(dialog_sites) / sizeof(*dialog_sites); ++i) {
        main[AMX_CIP] = dialog_sites[i];
        int dialog = collection_null(main, dialog_parent);
        assert(visible[dialog] && children_visible[dialog]);
        collection_hide(main, (int[]){4, dialog});
        collection_hide_children(main, (int[]){4, dialog});
        collection_show(main, (int[]){4, dialog});
        collection_show_children(main, (int[]){4, dialog});
        assert(visible[dialog] && children_visible[dialog]);
    }
    cells[0] = cells[1] = CONFIRM;
    collection_pad(popup_amx, pad);
    assert(cells[0] == CONFIRM && cells[1] == CONFIRM); /* Stock error acknowledgment. */
    cells[0] = cells[1] = DOWN;
    collection_pad(album, pad);
    assert(!cells[0] && !cells[1]);
    int saved_camera_writes = camera_writes;
    collection_position(main, (int[]){20, view.camera, 0, 0, 0, 0});
    assert(camera_writes == saved_camera_writes);

    receive_result = 0;
    mask = 0; /* The signed wait path disables the footer before committing. */
    main[AMX_CIP] = 0x14abc;
    collection_receive(main, message);
    assert(view.launching && view.phase == LIST && mask == 0);
    main[AMX_CIP] = 0x8a0c;
    cells[CATEGORY_MENU] = 0; /* Stop the fixture before its normal drawing pass. */
    collection_receive(main, message);
    assert(!view.launching && visible[view.root] && view.phase == LIST && view.selected == 9);
    assert(view.window_start == 5 && view.cover_tex == 31 && mask == 15);
    cells[0] = cells[1] = CONFIRM;
    collection_pad(album, pad);
    assert(cells[0] == CONFIRM && cells[1] == CONFIRM); /* A retry uses the original path. */
    album[1] = 900;
}

static void press_settings(unsigned button)
{
    if (settings.carousel) {
        int pad[] = {20, 0, 4, 8, 12, -1};
        cells[0] = cells[1] = 0;
        assert(settings_popup_pad(menu_amx, pad));
        cells[0] = cells[1] = button;
        assert(settings_popup_pad(menu_amx, pad));
        assert(!cells[0] && !cells[1]);
        return;
    }
    settings_frame(main_amx, 0, 4096, cells+1024);
    settings_frame(main_amx, button, 4096, cells+1024);
}

static void open_options(void);

static void check_jacket_routes(void)
{
    char uri[80];
    assert(!jacket_uri("pfs:/PP.NEXUS.SLUS_207.18/res",0,uri));
    jacket_exists = 1;
    assert(jacket_uri("pfs:/PP.NEXUS.SLUS-20718/res",0,uri));
    assert(jacket_uri("pfs:/PP.NEXUS.SLUS_207.18/res/jkt_001.png",1,uri));
    assert(!strcmp(uri,"file:" NX_JACKET_CACHE "/current/SLUS_207.18.png"));
    assert(!jacket_uri("pfs:/PP.NEXUS.SLUS_207.18/res/opl_ico.png",1,uri));
    assert(!jacket_uri("pfs:/PP.OTHER.SLUS_207.18/res/jkt_001.png",1,uri));
    ((int *)main_amx)[AMX_CIP] = 0xf160;
    ((int *)main_amx)[AMX_STACK_TOP] = sizeof cells;
    cells[ALBUM_TYPE] = 0;
    literal(cells+64,"pfs:/PP.NEXUS.SLUS_207.18/res/jkt_001.png");
    collection_jacket_lstat(main_amx,(int[]){12,256,64,68});
    assert(!strcmp(decoded_uri,uri));
    jacket_exists = 0;
    literal(cells+64,"pfs:/PP.NEXUS.SLUS_207.18/res/jkt_001.png");
    collection_jacket_lstat(main_amx,(int[]){12,256,64,68});
    assert(!strcmp(decoded_uri,"pfs:/PP.NEXUS.SLUS_207.18/res/jkt_001.png"));

    clear_art_cache(main_amx);
    registered_title = jacket_exists = 1;
    view.cache[0].index = 18;
    start_cached_art(main_amx,0,18,4096,cells+1024);
    assert(view.decoding == 6 && !strcmp(decoded_uri,uri));
    decoder_status = -1;
    poll_art(main_amx);
    assert(!view.decoding && !view.cache[0].cover_done);
    start_cached_art(main_amx,0,18,4096,cells+1024);
    assert(view.decoding == 2 && !strcmp(decoded_uri,"pfs:/PP.NEXUS.SLUS_207.18/res/opl_cov.png"));
}

static void check_game_settings(void)
{
    int pad[] = {20,0,4,8,12,-1};
    char path[SETTINGS_PATH_BYTES];
    int uri[TITLE_CELLS];
    literal(uri, "pfs:/PP.NEXUS.SLUS_207.18");
    assert(settings_path(uri, path) && !strcmp(path,"/opt0/bn/nexus/game-settings/PP.NEXUS.SLUS_207.18"));
    literal(uri, "pfs:/PP.NEXUS../other"); assert(!settings_path(uri, path));
    literal(uri, "pfs:/PP.NEXUS."); assert(!settings_path(uri, path));
    literal(uri, "pfs:/PP.NEXUS.A2345678901234567890123456789012"); assert(!settings_path(uri, path));

    registered_title = 1;
    initialize(); open_options();
    assert(options.has_settings && options.items[SETTINGS_OPTION]);
    options.cursor = SETTINGS_OPTION;
    options_frame(main_amx, CONFIRM, 4096, cells+1024);
    assert(settings.page == SETTINGS_MAIN && !writes && !options.bridge);
    assert(settings.root != view.root && parents[settings.heading] == settings.root);
    assert(visible[settings.root] && children_visible[settings.root]);
    press_settings(CONFIRM); assert(settings.page == SETTINGS_CORE);
    press_settings(DOWN); press_settings(CONFIRM); assert(settings.value.core == SETTINGS_CORE_NEUTRINO);
    press_settings(DOWN); press_settings(CONFIRM); assert(writes == 1 && settings.value.core == SETTINGS_CORE_NEUTRINO);
    press_settings(CANCEL); press_settings(DOWN); press_settings(CONFIRM); assert(settings.page == SETTINGS_DISPLAY);
    press_settings(DOWN); press_settings(DOWN);
    fail_rename = 1; press_settings(CONFIRM); assert(writes == 1 && !settings.value.display);
    fail_rename = 0; press_settings(CONFIRM); assert(settings.value.display == 2);
    press_settings(CANCEL); press_settings(DOWN); press_settings(CONFIRM); assert(settings.page == SETTINGS_COMPAT);
    press_settings(DOWN); press_settings(CONFIRM); assert(settings.value.compatibility == 1);
    press_settings(CANCEL); press_settings(CANCEL);
    assert(!settings.page && options.phase == OPT_OPEN && options.cursor == SETTINGS_OPTION && mask == 3);
    assert(!visible[settings.root] && !children_visible[settings.root]);
    assert(settings_open(main_amx, 0, 0, 4096, cells+1024));
    assert(settings.value.core == SETTINGS_CORE_NEUTRINO && settings.value.display == 2 && settings.value.compatibility == 1);
    changed_key = 1; press_settings(CONFIRM);
    assert(!settings.page && options.phase == OPT_EXIT && writes == 3);

    initialize();
    view.phase = COLLECTION; view.library_page = 1; view.list = 0;
    popup_flags[15] = popup_flags[16] = 1;
    literal(cells+2604/4,"title = Options ; group = optmenu1 ; id = ");
    settings_popup_attach(main_amx,(int[]){16,800,864,880,2604});
    settings_popup_attach(popup_amx,(int[]){16,801,408,424,156});
    native_choice = 2; cells[0] = cells[1] = CONFIRM;
    assert(!settings_popup_pad(menu_amx,pad) && cells[1] == CONFIRM);
    native_choice = 3;
    assert(settings_popup_pad(menu_amx,pad) && !cells[1] && settings.page == SETTINGS_MAIN);
    assert(!popup_flags[15] && !popup_flags[16] && settings.value.display == 2);
    assert(settings.root != view.root && parents[settings.rows[0]] == settings.root);
    assert(visible[settings.root] && children_visible[settings.root]);
    assert(!strcmp(label_text[settings.heading], "Game Settings"));
    press_settings(DOWN); press_settings(DOWN); press_settings(DOWN); press_settings(CONFIRM);
    assert(writes == 4 && !settings.value.core && !settings.value.display && !settings.value.compatibility);
    press_settings(CANCEL);
    assert(!settings.page && popup_flags[15] && popup_flags[16] && settings.release && mask == 15);
    cells[0] = cells[1] = CANCEL;
    assert(settings_popup_pad(menu_amx,pad) && !cells[1]);
    assert(settings_popup_pad(menu_amx,pad) && !settings.release);
    assert(!settings_popup_pad(menu_amx,pad));
    saved_record[5] = SETTINGS_CORE_OPL;
    struct game_preferences preference;
    assert(!settings_load(settings.path,&preference) && !preference.core);
    registered_title = 0;
    initialize();
    assert(options_bind(15,4096,cells+1024));
    assert(settings_open(main_amx,0,1,4096,cells+1024));
    assert(settings.page == SETTINGS_UNAVAILABLE && !strcmp(label_text[settings.notice], "Unavailable for this entry"));
    assert(visible[settings.root] && children_visible[settings.root]);
    assert(writes == 4);
}

static void check_sonic_launch(void)
{
    int *amx = main_amx;
    initialize();
    view.library_page = 1;
    boot_type = 2;
    amx[AMX_STACK] = 8192;
    amx[AMX_STACK_TOP] = sizeof(cells);
    memcpy(saved_record, "NXGS\1\1\2\x2d", 8);
    saved_bytes = 8;
    for (unsigned i = 0; i < 5; ++i) {
        boot_path = i == 1 ? "hdd0:PP.OTHER.SLUS_207.19:PATINFO" : "hdd0:PP.NEXUS.SLUS_207.18:PATINFO";
        amx[AMX_CIP] = 0x1426c;
        if (i == 2) saved_record[6] = saved_record[7] = 0;
        if (i == 3) saved_record[7] = 0x80;
        assert(collection_sonic_path(amx, (int[]){12, 0, 8192, 0}) == 2);
        amx[AMX_CIP] = i == 4 ? 0x120b8 : 0x1490c;
        assert(collection_sonic_commit(amx, (int[]){4, 3}) == 17);
        assert(boot_count == (i == 0 ? 4 : 3) && boot_slot_writes == 1);
        assert(collection_sonic_commit(amx, (int[]){4, 3}) == 17 && boot_count == 3);
        if (i == 3) memcpy(saved_record, "NXGS\1\1\2\x2d", 8);
    }
}

static void open_options(void)
{
    options_begin(OPTIONS);
    assert(options.phase == OPT_ENTER && options.selected == 9 && options.album == 105);
    now=14; options_frame(main_amx, CONFIRM, 4096, cells+1024);
    assert(options.phase == OPT_ENTER && !options.trigger);
    assert(xy[view.cover][0] == 330 && xy[view.rows[0]][0] == -284);
    now=28; options_frame(main_amx, 0, 4096, cells+1024);
    assert(options.phase == OPT_OPEN && mask == 3);
    assert(xy[view.cover][0] == 160 && xy[view.cover][1] == 225);
    assert(xy[options.items[0]][0] == 338 && xy[view.rows[0]][0] == -624);
    assert(xy[options.name][1] == 92); /* Clear the cover's top edge. */
    assert(selector_target == options.items[0] && !options.glow);
}

static void stock_item_request(int *popup, int menu, int row)
{
    popup[AMX_CIP] = 0x3d10;
    cells[950] = option("ITEM");
    cells[951] = menu;
    cells[953] = row;
    receive_result = 1;
    collection_receive(popup, (int[]){20, 3800, 3804, 3808, 3812, 3816});
    receive_result = 0;
}

static void stock_item(int *popup, int menu, int row, int label)
{
    stock_item_request(popup, menu, row);
    popup[AMX_CIP] = 0x5a3c;
    collection_attach(popup, (int[]){16, label, 1132, 1144, 156});
}

#if NEXUS_PS1_PREVIEW
static void check_ps1_settings_pad(int list)
{
    const int pad[] = {20,0,4,8,12,-1};
    initialize();
    view.phase = list ? LIST : COLLECTION;
    view.ordered_options = view.library_page = 1;
    options.phase = list ? OPT_OEM : OPT_CLOSED;
    settings.menu = 801;
    options.popup = settings.popup = stock_popup = 800;
    ((int *)menu_amx)[1] = settings.menu;
    popup_flags[15] = popup_flags[16] = 1;
    registered_title = 4;
    int previous_card = list ? NX_PS1_CARD_GAME : NX_PS1_CARD_SHARED;
    memcpy(saved_record, "NXPV", 4);
    saved_record[4] = previous_card;
    saved_bytes = 5;
    ps1_choice = ps1_default_choice = -1;
    ps1_snapshot_capable = 1;
    accent_link = "../accents/green";
    assert(options_bind(view.catalog_count,4096,cells+1024));
    assert(settings_open(main_amx,CONFIRM,1,4096,cells+1024));
    assert(settings.page == SETTINGS_PS1_CARD && !settings.cursor && saved_record[4] == previous_card);
    assert(settings.stock_root && settings.stock_focus && settings.accent == 3);
    assert(focus_texture[settings.stock_focus] == (51 ^ (int)0x89f974c3));
    int checked, disabled;
    assert(settings.ps1_default_choice == NX_PS1_USE_VIRTUAL);
    assert(!strcmp(settings_row_name(0, &checked, &disabled), "Use Default (Virtual)") && checked && !disabled);
    assert(!strcmp(settings_row_name(PS1_DISC_ASSIGNMENT_ROW, &checked, &disabled), "Disc Assignment"));
    const char *vmc_notice = list ? "Using this game's saved cards" : "Using Shared PS1 VMC Pair";
    assert(!strcmp(settings_notice(), vmc_notice));
    assert(settings.disc_count == 2 && settings_row_count() == 4);
    assert(!strcmp(settings_row_name(NX_PS1_USE_PHYSICAL, &checked, &disabled), "Physical Memory Card") &&
           !checked && !disabled);
    assert(settings_ps1_title_choice(settings.path, previous_card | NX_PS1_CARD_PHYSICAL_READ) == NX_PS1_USE_VIRTUAL);
    assert(settings_ps1_title_choice(settings.path, previous_card | NX_PS1_CARD_PHYSICAL_WRITE) == NX_PS1_USE_PHYSICAL);
    assert(settings_save_ps1_choice(settings_ps1_default_path, NX_PS1_USE_PHYSICAL));
    settings.ps1_default_choice = settings_ps1_default_card();
    assert(!strcmp(settings_row_name(0, &checked, &disabled), "Use Default (Physical)") && checked);
    const char *physical_notice = list ? "Slot 1 physical. Slot 2 game's VMC." : "Slot 1 physical. Slot 2 shared VMC.";
    assert(!strcmp(settings_notice(), physical_notice));
    for (int choice = NX_PS1_USE_VIRTUAL; choice <= NX_PS1_USE_PHYSICAL; ++choice) {
        settings.cursor = choice;
        settings.buttons = 0;
        settings_frame(main_amx, CONFIRM, 4096, cells+1024);
        assert(ps1_choice == choice && settings_ps1_title_choice(settings.path, settings.ps1_card) == choice);
        assert(!strcmp(settings_notice(), choice == NX_PS1_USE_VIRTUAL ? vmc_notice : physical_notice));
        assert(saved_record[4] == previous_card);
    }
    ps1_snapshot_capable = 0;
    settings.ps1_physical_available = settings_ps1_physical_available();
    assert(settings_ps1_default_card() == NX_PS1_USE_VIRTUAL);
    int writes_before = writes;
    settings.cursor = NX_PS1_USE_PHYSICAL;
    settings.buttons = 0;
    settings_frame(main_amx, CONFIRM, 4096, cells+1024);
    assert(writes == writes_before && settings.ps1_card == previous_card &&
           saved_bytes == 5 && saved_record[4] == previous_card);
    settings.cursor = NX_PS1_USE_DEFAULT;
    settings.ps1_default_choice = settings_ps1_default_card();
    settings.buttons = 0;
    settings_frame(main_amx, CONFIRM, 4096, cells+1024);
    assert(ps1_choice == NX_PS1_USE_DEFAULT && !strcmp(settings_notice(), vmc_notice));
    int *popup = popup_amx, *menu = menu_amx;
    for (int page = 0; page < 3; ++page) {
        int rows = settings_row_count();
        assert(rows == (page == 1 ? 5 : 4));
        popup[1] = settings.stock_root;
        collection_attach(popup, (int[]){16, 802, 408, 424, 156});
        for (int row = 0; row < rows; ++row) stock_item(popup,802,row,665+row);
        menu[1] = 802;
        native_choice = settings.cursor;
        cells[0] = cells[1] = 0;
        assert(settings_popup_pad(menu,pad) && selector_target == 665+native_choice);
        if (page == 0) {
            cells[0] = cells[1] = DOWN;
            assert(!settings_popup_pad(menu,pad) && cells[1] == DOWN);
            native_choice = PS1_DISC_ASSIGNMENT_ROW;
            cells[0] = cells[1] = 0;
            assert(!settings_popup_pad(menu,pad) && selector_target == 665+PS1_DISC_ASSIGNMENT_ROW);
        }
        cells[0] = cells[1] = page == 0 ? CONFIRM : CANCEL;
        assert(settings_popup_pad(menu,pad));
        menu[1] = 801;
        assert(settings_popup_pad(menu_amx,pad));
        if (page == 0) assert(settings.page == SETTINGS_PS1_DISCS && disc_choice.count == 2);
        if (page == 1) {
            assert(settings.page == SETTINGS_PS1_CARD && settings.cursor == PS1_DISC_ASSIGNMENT_ROW);
            assert(!strcmp(settings_notice(), vmc_notice));
        }
    }
    assert(!settings.page && visible[stock_popup]);
    settings.release = 0;
    settings.disc_count = settings_group_count();
    assert(settings.disc_count == 2);
    native_choice = OPTION_DELETE;
    menu[1] = 801;
    cells[0] = cells[1] = CONFIRM;
    assert(settings_popup_pad(menu,pad) && settings.page == SETTINGS_LAUNCH_DISC);
    assert(!strcmp(settings_row_name(1,&checked,&disabled),"Disc 2") && !disabled);
    settings.buttons = 0;
    settings.cursor = 1;
    requested_disc = 0;
    settings_frame(main_amx,CONFIRM,4096,cells+1024);
    assert(requested_disc == 2);
    settings_close(main_amx,CANCEL,4096,cells+1024);
    accent_link = 0;
    popup[1] = 800;
    stock_popup = registered_title = saved_bytes = 0;
}
#endif

static void check_stock_carousel_focus(void)
{
    initialize();
    view.phase = COLLECTION;
    view.ordered_options = view.library_page = 1;
    int shared = view.focus_visual = 614;
    visible[shared] = children_visible[shared] = 1;
    int *popup = popup_amx, *menu = menu_amx, *focus = (int *)other_amx + 16;
    int *header = (int *)(uintptr_t)(unsigned)popup[0] + 32;
    header[3] = 868;
    header[4] = 12580;
    focus[0] = (int)(uintptr_t)header;
    focus[AMX_CIP] = 0x650;

    settings.popup = stock_popup = 800;
    settings.menu = 801;
    settings.option_rows[OPTION_SETTINGS] = 650;
    popup_flags[15] = popup_flags[16] = 1;
    native_choice = OPTION_SETTINGS;
    literal(options.url, "pfs:/PP.NEXUS.SLUS_207.18");
    accent_link = "../accents/green";
    assert(settings_open(main_amx, CONFIRM, 1, 4096, cells+1024));
    settings.opl_available = 1; /* Exercise the full both-core menu in this fixture. */
    int private_focus = focus[1] = settings.stock_focus;
    assert(private_focus && private_focus != shared && !visible[private_focus] && !visible[shared]);
    assert(focus_texture[private_focus] == (51 ^ (int)0x89f974c3));
    collection_show(main_amx, (int[]){4, shared});
    collection_show_children(main_amx, (int[]){4, shared});
    assert(!visible[shared] && !children_visible[shared]);

    popup[1] = settings.stock_root;
    popup[AMX_CIP] = 0x5850;
    int row_color[] = {20, 665, real(.215f), real(.708f), real(.999f), real(.5f)};
    collection_settings_set_color(popup, row_color);
    assert(color_entry == SET_COLOR && color_args[2] == real(.32f) && color_args[3] == real(1) &&
           color_args[4] == real(.55f) && color_args[5] == row_color[5]);
    collection_settings_set_color(main_amx, row_color);
    assert(color_entry == APPEARANCE_SET_COLOR && color_args[2] == row_color[2]);
    popup[AMX_CIP] = 0x5a3c;
    collection_attach(popup, (int[]){16, 802, 408, 424, 156});
    int rows = settings_row_count();
    assert(rows == 7);
    for (int row = rows - 1; row >= 0; --row)
        stock_item(popup, 802, row, 665+row);
    stock_item(popup, 802, 1, 674);
    stock_item(popup, 801, 1, 673);
    menu[1] = 802;
    const int pad[] = {20, 0, 4, 8, 12, -1};
    cells[0] = cells[1] = 0;
    native_choice = 0;
    collection_pad(menu, pad);
    assert(selector_recipient == private_focus && selector_target == 665 && !visible[private_focus]);
    cells[0] = selector_target;
    cells[1] = option("LABL");
    settings_focus_received(focus);
    assert(visible[private_focus] && !visible[shared]);

    cells[0] = cells[1] = DOWN;
    collection_pad(menu, pad);
    assert(cells[0] == DOWN && cells[1] == DOWN);
    native_choice = 1; /* The signed menu advances after PadState returns. */
    cells[0] = cells[1] = 0;
    collection_pad(menu, pad);
    assert(selector_recipient == private_focus && selector_target == 674);
    cells[0] = 650;
    cells[1] = option("LABL");
    focus[1] = shared;
    settings_focus_received(focus);
    assert(settings.stock_focus_pending && settings.stock_focus_target == 674 && !visible[shared]);
    focus[1] = private_focus;
    cells[0] = 674;
    settings_focus_received(focus);
    assert(visible[private_focus] && !settings.stock_focus_pending);
    for (int row = 2; row < rows; ++row) {
        cells[0] = cells[1] = DOWN;
        collection_pad(menu, pad);
        assert(cells[0] == DOWN && cells[1] == DOWN);
        native_choice = row;
        cells[0] = cells[1] = 0;
        collection_pad(menu, pad);
        assert(selector_recipient == private_focus && selector_target == 665+row);
        cells[0] = selector_target;
        cells[1] = option("LABL");
        settings_focus_received(focus);
        assert(visible[private_focus]);
    }

    int before_close = destroys;
    settings_close(main_amx, CANCEL, 4096, cells+1024);
    assert(!settings.stock_focus && destroys == before_close+2);
    assert(visible[shared] && selector_recipient == shared && selector_target == 650);
    accent_link = "../accents/classic";
    assert(settings_open(main_amx, CONFIRM, 1, 4096, cells+1024));
    assert(!settings.accent && focus_texture[settings.stock_focus] == 31);
    settings_close(main_amx, CANCEL, 4096, cells+1024);
    accent_link = 0;
    popup[1] = 800;
    menu[1] = 801;
    stock_popup = 0;
}

static void check_stock_list_options(void)
{
    initialize();
    view.ordered_options = view.library_page = 1;
    int *main = main_amx, *popup = popup_amx, *album = other_amx;
    rail.script = main;
    rail.owner = view.owner;
    registered_title = 1;
    int focus = view.focus_visual = 614;
    stock[STOCK_ROOTS-1].object = focus;
    stock[STOCK_ROOTS-1].owner = view.owner;
    stock[STOCK_ROOTS-1].visible = stock[STOCK_ROOTS-1].children = 1;
    visible[focus] = children_visible[focus] = 0;
    const int pad[] = {20, 0, 4, 8, 12, -1};
    const int parent[] = {4, 5};
    options_begin(OPTIONS);
    assert(!options.heading && !options.items[0]);
    now = OPT_TICKS;
    options_frame(main, OPTIONS, 4096, cells+1024);
    assert(options.phase == OPT_OEM && options.trigger && xy[view.cover][0] == 160);
    assert(!text_selector_debug[2]);
    album[1] = view.album;
    assert(options_pad(album, pad) && cells[1] == OPTIONS && !options.trigger);
    assert(options_pad(album, pad) && !cells[1]);

    main[AMX_CIP] = 0x47c4;
    main[AMX_FRAME] = 640;
    cells[161] = 0xb7a8;
    int unrelated = collection_null(main, parent);
    assert(!visible[unrelated] && !options.popup);
    cells[161] = 0xb7a4;
    options.cursor = OPTION_INFO;
    stock_popup = popup[1] = collection_null(main, parent);
    assert(popup[1] == options.popup && visible[popup[1]] && cells[166] == OPTION_INFO);
    popup_flags[15] = popup_flags[16] = 1;
    accent_link = "../accents/amber";
    collection_attach(main, (int[]){16, options.popup, 864, 880, 2604});
    collection_attach(popup, (int[]){16, 801, 408, 424, 156});
    int row_color[] = {20, 651, 0, 0, 0, real(.5f)};
    popup[AMX_CIP] = 0x2ef4;
    collection_settings_set_color(popup, row_color);
    assert(color_entry == SET_COLOR && color_args[2] == real(1) && color_args[3] == real(.64f) &&
           color_args[4] == real(.16f) && color_args[5] == row_color[5]);
    stock_item_request(popup, 801, OPTION_DELETE);
    popup[AMX_CIP] = 0x5850;
    settings.read_only = 1;
    collection_settings_set_color(popup, row_color);
    assert(color_entry == SET_COLOR && color_args[2] == real(.42f) && color_args[3] == real(.24f) &&
           color_args[4] == real(.055f) && color_args[5] == row_color[5]);
    settings.read_only = 0;
    for (int row = OPTION_COUNT - 1; row >= 0; --row)
        stock_item(popup, 801, row, 650+row);
    assert(settings.menu == 801 && settings.release);
    assert(visible[focus] && children_visible[focus] && !visible[unrelated]);
    int *focus_amx = (int *)other_amx + 16;
    int *focus_header = (int *)(uintptr_t)(unsigned)popup[0] + 32;
    focus_header[3] = 868;
    focus_header[4] = 12580;
    focus_amx[0] = (int)(uintptr_t)focus_header;
    focus_amx[1] = focus;
    focus_amx[AMX_CIP] = 0x650;
    cells[0] = 650+OPTION_SETTINGS;
    cells[1] = option("LABL");
    int amber = 52 ^ (int)0x89f974c3;
    settings_focus_received(focus_amx);
    assert(focus_texture[focus] == amber);
    cells[0] = cells[1] = OPTIONS;
    assert(settings_popup_pad(menu_amx, pad) && !cells[1] && settings.release);
    assert(settings_popup_pad(menu_amx, pad) && !settings.release);
    cells[0] = cells[1] = DOWN;
    assert(!settings_popup_pad(menu_amx, pad) && cells[1] == DOWN);
    cells[0] = cells[1] = DOWN;
    assert(!settings_popup_pad(menu_amx, pad) && !cells[0] && !cells[1]);
    native_choice = OPTION_SETTINGS;
    cells[0] = cells[1] = CONFIRM;
    assert(settings_popup_pad(menu_amx, pad) && !cells[1] && settings.page == SETTINGS_MAIN);
    assert(!visible[stock_popup] && !children_visible[stock_popup]);
    assert(!visible[focus] && !children_visible[focus]);
    int private_focus = settings.stock_focus;
    assert(private_focus && private_focus != focus && focus_texture[focus] == amber);
    assert(focus_texture[private_focus] == amber);
    collection_show(main, (int[]){4, focus});
    assert(!visible[focus]);
    assert(settings.stock_root && !settings.heading && !settings.rows[0]);
    int first_page = settings.stock_root;
    int fade[] = {32, 665, 0, 0, 0, real(1), real(300), 0, 1};
    popup[AMX_CIP] = 0x2f4c;
    assert(collection_settings_title_fade(popup, fade) == 17 && title_duration == real(300));
    assert(color_entry == ANIM_COLOR && color_args[3] == real(.64f));
    popup[AMX_CIP] = 0x45f4;
    fade[5] = 0;
    assert(collection_settings_title_fade(popup, fade) == 17 && color_args[3] == real(.64f) && !color_args[5]);
    fade[5] = real(1);
    popup[AMX_CIP] = 0x2f4c;
    popup[1] = settings.stock_root;
    assert(collection_settings_title_fade(popup, fade) == 17 && title_duration == real(140));
    assert(color_entry == ANIM_COLOR && color_args[2] == real(1) && color_args[3] == real(.64f) &&
           color_args[4] == real(.16f) && color_args[5] == fade[5]);
    assert(fade[6] == real(300));
    popup[AMX_CIP] = 0x5a3c;
    collection_attach(popup, (int[]){16, 802, 408, 424, 156});
    assert(settings.stock_menu == 802 && !visible[private_focus] && !settings.stock_focus_pending);
    literal(cells+100, "label");
    literal(cells+200, "NX Settings Row 0");
    assert(settings_stock_dom(popup, (int[]){16, 0, 400, 800, 64}));
    assert(entry_file(popup, 800, "Core"));
    int *menu = menu_amx;
    menu[1] = 802;
    int animation[] = {20, option("ANIM"), 832, 836, 840, 844};
    menu[AMX_CIP] = 0x35c0;
    cells[208] = real(200);
    assert(collection_option_reply(menu, animation) && cells[208] == real(120));
    menu[1] = 801;
    cells[208] = real(200);
    assert(collection_option_reply(menu, animation) && cells[208] == real(200));
    menu[1] = 802;
    focus_amx[1] = private_focus;
    cells[0] = cells[1] = 0;
    assert(settings_popup_pad(menu, pad) && !settings.stock_release);
    assert(!settings.stock_focus_pending && !visible[private_focus]);
    for (int row = settings_row_count() - 1; row >= 0; --row)
        stock_item(popup, 802, row, 665+row);
    native_choice = 0;
    assert(!settings_popup_pad(menu, pad));
    assert(settings.stock_focus_pending && selector_target == 665 && !visible[private_focus]);
    settings_focus_received(focus_amx);
    assert(!settings.stock_focus_pending && !settings.stock_focus_target && !visible[private_focus]);
    assert(!settings_popup_pad(menu, pad) && settings.stock_focus_pending);
    cells[0] = 665;
    cells[1] = option("LABL");
    empty_focus_rect = 1;
    settings_focus_received(focus_amx);
    assert(settings.stock_focus_pending && !visible[private_focus] && !children_visible[private_focus]);
    empty_focus_rect = 0;
    settings_focus_received(focus_amx);
    assert(!settings.stock_focus_pending && visible[private_focus] && children_visible[private_focus]);
    cells[1] = 0;
    settings_focus_received(focus_amx);
    assert(!visible[private_focus] && !settings.stock_focus_target);
    assert(!settings_popup_pad(menu, pad) && settings.stock_focus_pending);
    cells[0] = selector_target;
    cells[1] = option("LABL");
    settings_focus_received(focus_amx);
    assert(visible[private_focus]);
    menu[AMX_CIP] = 0x41f0;
    cells[149] = 16;
    cells[0] = cells[1] = DOWN;
    assert(!settings_popup_pad(menu, pad) && cells[0] == DOWN && cells[1] == DOWN && !cells[149]);
    native_choice = 1;
    cells[149] = 16;
    cells[0] = cells[1] = DOWN;
    assert(!settings_popup_pad(menu, pad) && !cells[0] && !cells[1] && cells[149] == 16);
    assert(selector_recipient == private_focus && selector_target == 666);
    cells[0] = 666;
    cells[1] = option("LABL");
    settings_focus_received(focus_amx);
    assert(visible[private_focus]);
    cells[0] = 665;
    cells[1] = option("LABL");
    settings_focus_received(focus_amx);
    assert(!visible[private_focus] && !settings.stock_focus_target);
    cells[0] = cells[1] = RIGHT;
    assert(!settings_popup_pad(menu, pad) && !cells[0] && !cells[1] && selector_target == 666);
    cells[0] = cells[1] = DOWN;
    assert(!settings_popup_pad(menu, pad) && cells[0] == DOWN && cells[1] == DOWN && !cells[149]);
    settings.value.display = settings.value.opl_display = 0;
    cells[0] = cells[1] = CONFIRM;
    assert(settings_popup_pad(menu, pad) && settings.pending_button == CONFIRM);
    menu[1] = 801;
    assert(settings_popup_pad(menu, pad) && settings.page == SETTINGS_DISPLAY && settings.cursor == 0);
    assert(settings.stock_root != first_page && !settings.stock_menu && !visible[private_focus]);
    for (int next_page = SETTINGS_MAIN; next_page >= SETTINGS_CLOSED; --next_page) {
        popup[1] = settings.stock_root;
        collection_attach(popup, (int[]){16, 802, 408, 424, 156});
        for (int row = settings_row_count() - 1; row >= 0; --row)
            stock_item(popup, 802, row, 675+row);
        menu[1] = 802;
        native_choice = settings.cursor;
        cells[0] = cells[1] = 0;
        assert(settings_popup_pad(menu, pad));
        assert(settings.stock_focus_pending && selector_target == 675+native_choice && !visible[private_focus]);
        cells[0] = selector_target;
        cells[1] = option("LABL");
        settings_focus_received(focus_amx);
        assert(visible[private_focus]);
        cells[0] = cells[1] = CANCEL;
        assert(settings_popup_pad(menu, pad) && settings.pending_button == CANCEL);
        menu[1] = 801;
        assert(settings_popup_pad(menu, pad) && settings.page == next_page);
    }
    popup[1] = stock_popup;
    assert(!settings.page && visible[stock_popup] && children_visible[stock_popup]);
    assert(visible[focus] && children_visible[focus] && selector_target == 650+OPTION_SETTINGS);
    focus_amx[1] = focus;
    cells[0] = selector_target;
    cells[1] = option("LABL");
    settings_focus_received(focus_amx);
    assert(focus_texture[focus] == amber);
    cells[0] = 211;
    settings_focus_received(focus_amx);
    assert(focus_texture[focus] == 31);
    accent_link = 0;
    cells[0] = cells[1] = 0;
    assert(settings_popup_pad(menu_amx, pad) && !settings.release);
    native_choice = OPTION_INFO;
    cells[0] = cells[1] = CONFIRM;
    assert(!settings_popup_pad(menu_amx, pad) && cells[1] == CONFIRM);
    main[AMX_CIP] = 0x51fc;
    options.cursor = OPTION_FAVORITE;
    cells[1] = 8+OPTION_INFO;
    collection_option_reply(main, pad);
    assert(cells[1] == 10 && options.cursor == OPTION_INFO);
    assert(!visible[focus] && !children_visible[focus]);
    changed_key = 1;
    cells[1] = 8+OPTION_DELETE;
    collection_option_reply(main, pad);
    assert(cells[1] == 7 && options.cursor == OPTION_INFO);
    cells[1] = CONFIRM;
    assert(settings_popup_pad(menu_amx, pad) && !cells[1]);
    assert(settings_popup_pad(menu_amx, pad) && cells[1] == CANCEL);
    dead_object = options.popup;
    options_frame(main, CANCEL, 4096, cells+1024);
    assert(options.phase == OPT_EXIT);
    now += OPT_TICKS;
    options_frame(main, 0, 4096, cells+1024);
    assert(options.phase == OPT_CLOSED && mask == 15 && xy[view.cover][0] == 500);
    assert(view.selected == 9 && view.window_start == 5 && view.cover_tex == 31);
    assert(!visible[focus] && stock[STOCK_ROOTS-1].visible && stock[STOCK_ROOTS-1].children);
    stock_popup = dead_object = registered_title = 0;
}

static void test_navigator_accents(int *header, int *amx)
{
    amx[0] = (int)(uintptr_t)header;
    header[3] = 820;
    header[4] = 9240;
    amx[AMX_CIP] = 0x68c;
    int row[] = {20, 12, 1046227190, 1060454269, 1065336439, 0};
    accent_link = "../accents/green";
    collection_settings_set_color(amx, row);
    assert(color_entry == SET_COLOR && color_args[2] == real(.32f) && color_args[5] == 0);
    assert(row[2] == 1046227190);

    amx[AMX_CIP] = 0x19f8;
    int disabled[] = {32, 12, 1022739087, 1043878380, 1052266988, real(.4f), real(200), 0, 1};
    assert(collection_settings_title_fade(amx, disabled) == 17);
    assert(color_entry == ANIM_COLOR && color_args[2] == real(.07f) &&
           color_args[3] == real(.38f) && color_args[4] == real(.17f));
    assert(!memcmp(color_args+5, disabled+5, 4*sizeof(int)));
    ++amx[AMX_CIP];
    collection_settings_title_fade(amx, disabled);
    assert(color_entry == APPEARANCE_ANIM_COLOR && !memcmp(color_args, disabled, sizeof(disabled)));

    header[3] = 1516;
    header[4] = 25076;
    amx[AMX_CIP] = 0x1360;
    int texture_args[] = {16, 12, 31, 0, -1};
    carousel_apply_texture(amx, texture_args);
    assert(focus_texture[12] == (51 ^ (int)0x89f974c3) && texture_args[2] == 31);
    accent_link = "../accents/red";
    carousel_apply_texture(amx, texture_args);
    assert(focus_texture[12] == 31);
    accent_link = "../accents/classic";
    carousel_apply_texture(amx, texture_args);
    assert(focus_texture[12] == 31);

    header[3] = 2644;
    header[4] = 64976;
    amx[AMX_CIP] = 0x1644;
    accent_link = "../accents/amber";
    carousel_apply_texture(amx, texture_args);
    assert(focus_texture[12] == (52 ^ (int)0x89f974c3) && texture_args[2] == 31);
    amx[AMX_CIP] = 0x9384; /* The same script also binds monitor artwork. */
    carousel_apply_texture(amx, texture_args);
    assert(focus_texture[12] == 31);
    amx[AMX_CIP] = 0x1644;
    accent_link = "../accents/classic";
    carousel_apply_texture(amx, texture_args);
    assert(focus_texture[12] == 31);

    header[3] = 820;
    header[4] = 9240;
    amx[AMX_CIP] = 0x68c;
    collection_settings_set_color(amx, row);
    assert(color_entry == APPEARANCE_SET_COLOR && !memcmp(color_args, row, sizeof(row)));
    accent_link = 0;
}

int main(int argc, char **argv)
{
    int *memory=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    assert(memory != MAP_FAILED && (uintptr_t)memory <= UINT32_MAX);
    test_navigator_accents(memory+32, memory+144);
    int *general=memory+16;
    memory[3]=2788;memory[4]=89048;general[3]=1036;general[4]=27340;
    main_amx=memory+64;popup_amx=memory+80;menu_amx=memory+96;other_amx=memory+112;
    ((int *)main_amx)[0]=((int *)popup_amx)[0]=(int)(uintptr_t)memory;
    ((int *)menu_amx)[0]=((int *)other_amx)[0]=(int)(uintptr_t)general;
    ((int *)main_amx)[1]=77;((int *)popup_amx)[1]=800;((int *)menu_amx)[1]=801;((int *)other_amx)[1]=900;
#if NEXUS_PS1_PREVIEW
    if (argc == 2 && !strcmp(argv[1], "--ps1-card-settings")) {
        check_ps1_settings_pad(0);
        check_ps1_settings_pad(1);
        munmap(memory, 4096);
        puts("PS1 card settings passed in Carousel and List.");
        return 0;
    }
#else
    (void)argv;
#endif
    assert(argc == 1);
    initialize();open_options();
    collection_position(main_amx,(int[]){20,10,0,0,0,0});
    assert(camera_writes==0);
    now=29;options_frame(main_amx,CONFIRM,4096,cells+1024);
    assert(options.phase==OPT_NATIVE && options.trigger && options.bridge==1);
    assert(!text_selector_debug[2]); /* Own glow is hidden while native actions own input. */
    literal(cells+2604/4,"title = Options ; group = optmenu1 ; id = ");
    collection_attach(main_amx,(int[]){16,800,864,880,2604});
    collection_attach(popup_amx,(int[]){16,801,408,424,156});
    assert(options.menu==801 && options.menu_choice==2 && attaches==3);
    int pad[]={20,0,4,8,12,-1};
    options_pad(menu_amx,pad);
    assert(cells[0]==DOWN && cells[1]==DOWN && options.bridge==1);
    ++native_choice;
    options_pad(menu_amx,pad);assert(!cells[0] && !cells[1]);
    now+=24;options_pad(menu_amx,pad);assert(cells[1]==DOWN);++native_choice;
    now+=24;options_pad(menu_amx,pad);
    assert(native_choice==2 && cells[0]==CONFIRM && cells[1]==CONFIRM && options.bridge==2);
    options_pad(menu_amx,pad);assert(!cells[0] && !cells[1]);
    cells[0]=cells[1]=CANCEL;
    assert(!options_pad(other_amx,pad) && cells[1]==CANCEL); /* Real confirmation dialog input is untouched. */
    collection_attach(main_amx,(int[]){16,800,864,880,2604});
    collection_attach(popup_amx,(int[]){16,801,408,424,156});
    options_pad(menu_amx,pad);
    assert(cells[0]==CANCEL && cells[1]==CANCEL && options.bridge==3);
    mask=0;options_frame(main_amx,0,4096,cells+1024);
    assert(options.phase==OPT_OPEN && !options.bridge && mask==3);
    assert(text_selector_debug[2] && selector_target == options.items[0]);
    assert(view.selected==9 && view.window_start==5 && view.cover_tex==31);
    changed_key=1;options_frame(main_amx,CONFIRM,4096,cells+1024);
    assert(options.phase==OPT_OPEN && !options.trigger); /* Identity changed: no native operation. */
    changed_key=0;options_frame(main_amx,0,4096,cells+1024);
    options_frame(main_amx,CANCEL,4096,cells+1024);assert(options.phase==OPT_EXIT);
    now+=14;options_frame(main_amx,0,4096,cells+1024);assert(xy[view.cover][0]==330);
    now+=14;options_frame(main_amx,0,4096,cells+1024);
    assert(options.phase==OPT_CLOSED && mask==15 && xy[view.cover][0]==500 && xy[view.rows[0]][0]==56);
    assert(selector_target == view.rows[view.selected-view.window_start]);
    cells[0]=cells[1]=CANCEL;((int *)other_amx)[1]=105;
    assert(options_pad(other_amx,pad) && !cells[1] && !view.return_top_pending);
    assert(options_pad(other_amx,pad) && !options.latch);
    assert(!options_pad(other_amx,pad));
    assert(!destroys && !decodes && !camera_writes);
    initialize();view.count=0;options_begin(OPTIONS);assert(options.phase==OPT_CLOSED);
    check_game_settings();
    check_sonic_launch();
    check_jacket_routes();
    check_stock_list_options();
    check_stock_carousel_focus();
#if NEXUS_PS1_PREVIEW
    check_ps1_settings_pad(0);
    check_ps1_settings_pad(1);
#endif
    check_list_launch();
    munmap(memory,4096);
    puts("List Options, game settings, exFAT jacket routing and legacy fallback pass.");
    return 0;
}
