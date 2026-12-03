/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Scene ownership, native camera transitions, footer, and exclusive input. */
static int *object_pointer(int id)
{
    return (void *)(uintptr_t)(unsigned)guest_call(GET_OBJECT, (void *)(uintptr_t)id, 0, 0, 0);
}

static void get_pos(void *amx, int object, int saved[3], int offset, int *buffer);
static unsigned next_instruction(void *amx);
static int entry_file(void *amx, int offset, const char *expected);
#include "text_selector.inc"
#include "game_settings_store.inc"
#include "favorites_store.inc"
#include "list_options.inc"
static int navigator_game_supported(const int *uri);
static int navigator_game_index(void *amx, const int *uri);
static int navigator_game_toggle(void *amx, const int *uri, const int *title);
#include "game_settings_panel.inc"

/* The verified AMX interpreter saves the next code offset and the frame
 * offset before a native call. The current frame stores its return address
 * at +4 and its first argument at +12. Gate the exact signed entry sites. */
enum { AMX_CIP = 4, AMX_FRAME = 5, AMX_HEAP = 6, AMX_STACK = 8,
       AMX_STACK_TOP = 9, AMX_ERROR = 25, AMX_CELLS = 30, AMX_HEADER_DATA = 4 };
static void logo_bind(void *amx, const int *args);
#include "carousel_art.inc"

static unsigned next_instruction(void *amx)
{
    return word((unsigned char *)amx + AMX_CIP*4);
}

static int rail_scene(void *amx)
{
    return rail.owner > 0 && native(SCENE, amx, (int[]){4, 0}) == rail.owner;
}

static int library_entry(void *amx, unsigned next_pc)
{
    if (next_instruction(amx) != next_pc ||
        !find_script(amx, 2788, 89048))
        return 0;
    int *mode = address(amx, ALBUM_TYPE*4);
    int owner = self(amx);
    return mode && !*mode && owner > 0 && owner == native(SCENE, amx, (int[]){4, 0});
}

int collection_jacket_lstat(void *amx, const int *args)
{
    /* The signed Collection constructor passes this same 256-cell path to
     * SendMessageStr(DCDE) after a successful stock fileLstat. */
    if (args[0] == 12 && library_entry(amx, 0xf160)) {
        unsigned source = (unsigned)args[1], top = word((unsigned char *)amx + AMX_STACK_TOP*4);
        if (!(source & 3) && source < top && top-source >= 256*4) {
            char path[72], uri[80];
            int *buffer = address(amx, args[1]);
            if (jacket_cells(buffer, 256, path) && jacket_uri(path, 1, uri))
                literal(buffer, uri);
        }
    }
    return native(FILE_LSTAT, amx, args);
}

int collection_frame_rate(void *amx, const int *args)
{
    if (!args[0] && library_entry(amx, 0x2c)) {
        const unsigned char *context = amx;
        unsigned frame = word(context + AMX_FRAME*4);
        unsigned top = word(context + AMX_STACK_TOP*4);
        if (!(frame & 3) && frame >= word(context + AMX_STACK*4) &&
            top >= 16 && frame <= top - 16) {
            int *caller = address(amx, frame + 4);
            int *duration = address(amx, frame + 12);
            if (caller && duration && ((*caller == 0xe85c && *duration == 200) ||
                                       (*caller == 0xe944 && *duration == 0x43c80000)))
                return 0; /* The signed wait loop still yields once. */
        }
    }
    return native(FRAME_RATE, amx, args);
}

int collection_import_start(void *amx, const int *args)
{
    /* Section-only reconstruction reloads the saved rows. Native mutations
     * retain their own importer; explicit refresh publishes through its worker. */
    return !args[0] && (library_entry(amx, 0xf6ec) ||
        (amx == rail.script && rail.reload_only && library_entry(amx, 0xf9b0))) ?
        0 : native(IMPORT_START, amx, args);
}

int collection_import_status(void *amx, const int *args)
{
    if (!args[0] && library_entry(amx, 0xf704)) return 0;
    if (!args[0] && amx == rail.script && rail.reload_only && library_entry(amx, 0xf9c8)) {
        rail.reload_only = 0;
        return 0;
    }
    return native(IMPORT_STATUS, amx, args);
}

int collection_anim_state(void *amx, const int *args)
{
    /* game.bnx has already queried the catalog at this poll. Its ANMT
     * timer sets a minimum duration for the reading-data notice. */
    if (args[0] == 8 && args[2] == 4 && library_entry(amx, 0xea48))
        return 0;
    return native(ANIM_STATE, amx, args);
}

/* open-bn n_AttachScript/CreateScript construct the controller here; RunAll
 * executes it later. Gate its parent before its first possible draw, without
 * rewriting the signed controller or changing the engine's pinned layout. */
static int entry_file(void *amx, int offset, const char *expected)
{
    int *value = address(amx, offset);
    if (!value)
        return 0;
    int packed = (unsigned)value[0] > 255;
    for (unsigned i = 0; ; ++i) {
        unsigned c = packed ? ((unsigned)value[i/4] >> ((3-i%4)*8)) & 255 : (unsigned)value[i];
        if (c != (unsigned char)expected[i])
            return 0;
        if (!c)
            return 1;
    }
}

#include "logo_effects.inc"
#include "sonic_settings_launch.inc"
#if NEXUS_NAVIGATOR_SHUTDOWN
static void navigator_request_dashboard_exit(void)
{
    /* Stock main checks exit_flag before fading and releasing its resources. */
    *(volatile int *)(uintptr_t)0x101a1e40 = 1;
}
#endif
#include "navigator_games.inc"
static int collection_boot_disc(void *amx,const int *key,unsigned disc)
{
    char uri[40];unsigned i=0;
    if(!settings_managed_record(key,'P'))return 0;
    while(key[i] && i+1<sizeof(uri)){uri[i]=(char)key[i];++i;}
    uri[i]=0;
    return navigator_boot_runtime(amx,library_prepare_disc_launch(uri,'P',disc),'P');
}

int collection_catalog_query(void *amx, const int *args)
{
    if (args[0] != 4 || args[1] != 4148 || amx != rail.script || !rail.favorites ||
        !library_entry(amx, 0xff34))
        return native(DAT_SQL_EXEC, amx, args);
    int descending = entry_file(amx, args[1], "select * from sce_game where content_attr = 0 order by install_date desc");
    if (!descending && !entry_file(amx, args[1], "select * from sce_game where content_attr = 0 order by install_date asc"))
        return native(DAT_SQL_EXEC, amx, args);
    /* datSQLExec uses the caller's Script userdata and copies the query
     * before starting its worker. Give that single call a temporary AMX
     * context with independent packed-string storage. */
    static struct {
        int header[14];
        int query[(3*FAVORITE_BYTES+128)/4];
    } input;
    int context[AMX_CELLS];
    const int *original = amx;
    for (unsigned i = 0; i < AMX_CELLS; ++i) context[i] = original[i];
    /* This fmt6 amx_GetAddr uses base + header.dat, even with separate data. */
    input.header[AMX_HEADER_DATA] = sizeof(input.header);
    context[0] = (uintptr_t)&input;
    context[AMX_HEAP] = context[AMX_STACK] = context[AMX_STACK_TOP] = sizeof(input.query);
    favorites_query(input.query, favorites_load(), descending);
    int result = native(DAT_SQL_EXEC, context, (int[]){4, 0});
    ((int *)amx)[AMX_ERROR] = context[AMX_ERROR];
    return result;
}

int collection_category_cursor(void *amx, const int *args)
{
    if (args[0] == 8 && amx == rail.script && rail_scene(amx)) {
        unsigned pc = next_instruction(amx);
        if ((pc == 0xa38c && args[2] == 5328) || (pc == 0x97a8 && args[2] == CURSOR_NAME)) {
            int *category = address(amx, CATEGORY_MENU*4);
            if (category && args[1] == *category)
                return 0; /* Both rail rows use the stock catalog help/input. */
        }
    }
    return native(GET_PUBVAR, amx, args);
}

int collection_option_reply(void *amx, const int *args)
{
    int result = native(FIND_MESSAGE, amx, args);
    if (result && args[0] == 20) settings_row_animation(amx, args);
    if (result && args[0] == 20 && amx == rail.script && view.ordered_options &&
        rail_scene(amx) && next_instruction(amx) == 0x51fc) {
        int *frame = address(amx, word((unsigned char *)amx + AMX_FRAME*4));
        int *choice = address(amx, args[2]);
        /* Only the title Options caller of the shared popup wrapper. */
        if (!frame || frame[1] != 0xb7a4 || !choice) return result;
        options_focus(amx, 0);
        if (*choice >= 8 && *choice < 8+OPTION_COUNT) {
            int row = *choice-8;
            int action = row == OPTION_NAVIGATOR && settings.navigator_option ? 7 : option_action(row);
            if (options.phase == OPT_OEM && action != 7) {
                int offset, *buffer, same = 0;
                if (begin_scratch(amx, TITLE_CELLS, &offset, &buffer)) {
                    same = options_identity(offset, buffer);
                    end_scratch(amx, offset);
                }
                if (same && (row == OPTION_INFO || (!settings.read_only && !options_unavailable(row))))
                    options.cursor = row;
                else
                    action = 7;
            }
            *choice = action;
        }
    }
    return result;
}

static void loader_default_dom(void *amx, const int *args)
{
    if (!NEXUS_OPL_PREVIEW || args[0] != 16 || args[4] < 6 || !find_script(amx, 2644, 64976)) return;
    const char *label = 0;
    if (entry_file(amx, args[2], "label")) {
        int logo_mode = NEXUS_LOGO_EFFECTS ? logo_preference() : LOGO_OG;
        if (NEXUS_LOGO_EFFECTS && entry_file(amx, args[3], logo_label(logo_mode))) {
            label = logo_marked_label(logo_mode);
        }
        if (entry_file(amx, args[3], "Neutrino") && settings_default_core() == SETTINGS_CORE_NEUTRINO)
            label = "Neutrino *";
        else if (entry_file(amx, args[3], "OPL") && settings_default_core() == SETTINGS_CORE_OPL)
            label = "OPL *";
        else if (entry_file(amx, args[3], "Physical Memory Card") && settings_default_card() == CARD_PHYSICAL)
            label = "Physical Memory Card *";
        else if (entry_file(amx, args[3], "Shared 64 MB") && settings_default_card() == CARD_SHARED)
            label = "Shared 64 MB *";
        else if (entry_file(amx, args[3], "PS2 Logo On"))
            label = settings_default_logo() == SETTINGS_LOGO_ON ? "On *" : "On";
        else if (entry_file(amx, args[3], "PS2 Logo Off"))
            label = settings_default_logo() == SETTINGS_LOGO_OFF ? "Off *" : "Off";
    } else if (args[2] == 2876 && next_instruction(amx) == 0x2e10 && entry_file(amx, args[3], "subgroup")) {
        /* The signed link lookup follows the selected item's ID lookup.
         * Both interactive confirm callers reach this path. Startup does too. */
        const unsigned char *context = amx;
        unsigned frame = word(context + AMX_FRAME*4), stack = word(context + AMX_STACK*4);
        unsigned top = word(context + AMX_STACK_TOP*4);
        int *inner = (frame & 3) || frame < stack || frame >= top || top-frame < 8 ? 0 : address(amx, frame);
        if (!inner || inner[1] != 0xe180) return;
        unsigned caller = inner[0];
        int *outer = (caller & 3) || caller < stack || caller-stack < 132 || caller >= top || top-caller < 8 ? 0 : address(amx, caller);
        if (!outer || (outer[1] != 0x5cf0 && outer[1] != 0x7cfc)) return;
        int core = SETTINGS_CORE_DEFAULT;
        if (entry_file(amx, caller-132, "NEXUS-DEFAULT-NEUTRINO")) core = SETTINGS_CORE_NEUTRINO;
        else if (entry_file(amx, caller-132, "NEXUS-DEFAULT-OPL")) core = SETTINGS_CORE_OPL;
        if (core && !settings_save_default_core(core)) label = "disable";
        if (NEXUS_LOGO_EFFECTS && logo_apply_item(amx, caller-132) < 0) label = "disable";
        if (entry_file(amx, caller-132, "NEXUS-CARD-PHYSICAL") && !settings_save_default_card(CARD_PHYSICAL)) label = "disable";
        if (entry_file(amx, caller-132, "NEXUS-CARD-SHARED") && !settings_save_default_card(CARD_SHARED)) label = "disable";
        if (entry_file(amx, caller-132, "NEXUS-PS2LOGO-ON") && !settings_save_default_logo(SETTINGS_LOGO_ON)) label = "disable";
        if (entry_file(amx, caller-132, "NEXUS-PS2LOGO-OFF") && !settings_save_default_logo(SETTINGS_LOGO_OFF)) label = "disable";
    }
    if (label) {
        int *buffer = address(amx, args[3]);
        unsigned length = 0;
        packed_text(buffer, &length, label);
        packed_byte(buffer, &length, 0);
    }
}

int collection_dom_data(void *amx, const int *args)
{
    int result = native(DOM_GET_DATA, amx, args);
    if (!result) return result;
    loader_default_dom(amx, args);
    if (args[0] != 16 || args[4] < 6 || !find_script(amx, 2788, 89048) || !rail_scene(amx)) return result;
    if (settings_stock_dom(amx, args)) return result;
    const char *message = 0;
    if (amx == rail.script && rail.favorites && next_instruction(amx) == 0xbb4 &&
        entry_file(amx, args[3], "No data.")) {
        int *frame = address(amx, word((unsigned char *)amx + AMX_FRAME*4));
        if (frame && frame[1] == 0xf3cc) message = "No favorites yet";
    } else if (view.ordered_options && settings.favorite > 0 &&
               self(amx) == settings.popup && entry_file(amx, args[3], "Add to Favorites")) {
        message = "Remove from Favorites";
    } else if (view.ordered_options && args[4] >= 8 && self(amx) == settings.popup &&
               entry_file(amx, args[3], "Add to Navigator Menu")) {
        int offset, *buffer;
        if (begin_scratch(amx, 32, &offset, &buffer)) {
            literal(buffer, "id");
            if (native(DOM_GET_DATA, amx, (int[]){16, args[1], offset, offset + 16, 28}) &&
                entry_file(amx, offset + 16, "nexus_navigator")) {
                settings.navigator_option = 1;
                if (navigator_game_index(amx, options.url) >= 0) message = "Remove from Navigator Menu";
            }
            end_scratch(amx, offset);
        }
    }
    if (message) {
        int *buffer = address(amx, args[3]);
        unsigned length = 0;
        packed_text(buffer, &length, message);
        packed_byte(buffer, &length, 0);
    }
    return result;
}

int collection_dom_set_data(void *amx, const int *args)
{
    unsigned pc = next_instruction(amx);
    if (args[0] == 12 && ((pc == 0x23f0 && args[2] == 304) ||
                         (pc == 0x2420 && args[2] == 316)) && find_script(amx, 2644, 64976)) {
        const unsigned char *context = amx;
        unsigned frame = word(context + AMX_FRAME*4), top = word(context + AMX_STACK_TOP*4);
        if (!(frame & 3) && frame >= word(context + AMX_STACK*4) && frame <= top && top-frame >= 24) {
            int *call = address(amx, frame);
            if (call && call[1] == 0xde6c) {
                static const char *const returns[][2] = {
                    {"NEXUS-LOGO-PICKER", "NEXUS-CUSTOMIZE"},
                    {"NEXUS-DEFAULT-LOADER", "GROUP-UTILITY"},
                    {"NEXUS-CARD-DEFAULT", "NEXUS-DEFAULT-LOADER"},
                    {"NEXUS-APP-STATUS-OPL", "NEXUS-CHANNEL-APPS"},
                    {"NEXUS-APP-STATUS-WLE", "NEXUS-CHANNEL-APPS"},
                    {"NEXUS-APP-STATUS-SMS", "NEXUS-CHANNEL-APPS"},
                };
                /* These links go up one level. The signed forward-link helper
                 * would give the parent a Back link to its own child. */
                for (unsigned i = 0; i < sizeof(returns)/sizeof(returns[0]); ++i)
                    if (entry_file(amx, call[4], returns[i][0]) && entry_file(amx, call[3], returns[i][1]))
                        return 0;
            }
        }
    }
    return native(DOM_SET_DATA, amx, args);
}

#include "apps_live.inc"
#if NEXUS_STOCK_REFRESH
#include "stock_refresh.inc"
#else
#include "music_refresh.inc"
#endif

int collection_xml_load(void *amx, const int *args)
{
#if NEXUS_NAVIGATOR_SHUTDOWN
    if (shutdown_state.phase >= SHUTDOWN_DRAIN) return 0;
#endif
    if (navigator_game_link_selected(amx, args)) return 0;
#if NEXUS_MUSIC_REFRESH
    int music_result;
#if NEXUS_STOCK_REFRESH
    if (stock_refresh_xml(amx, args, &music_result))
#else
    if (music_refresh_xml(amx, args, &music_result))
#endif
        return music_result;
#endif
#if NEXUS_APPS_PREVIEW
    int apps_result;
    if (apps_load_xml(amx, args, &apps_result))
        return apps_result;
#endif
    if (args[0] == 16 && !args[4] && entry_file(amx, args[1], JACKET_REFRESH_URI)) {
        int offset, *buffer;
        if (begin_scratch(amx, 64, &offset, &buffer)) {
            literal(buffer, "file:/opt0/bn/script/game/game.xml");
            int pending=vmc_creation_pending();
            if(pending && NEXUS_PS1_PREVIEW)
                pending=guest_call(0x911ba0,"/opt0/bn/nexus/library/ps1/worker recover-volume",0,0,0)!=0;
            int status=pending?REFRESH_VOLUME_BUSY:0;
            if(!pending){
                if(NEXUS_LIBRARY_PREVIEW && guest_call(0x911ba0,"/opt0/bn/nexus/library/worker refresh",0,0,0))
                    status|=REFRESH_PS2_FAILED;
                if(NEXUS_PS1_PREVIEW && guest_call(0x911ba0,"/opt0/bn/nexus/library/ps1/worker refresh",0,0,0))
                    status|=REFRESH_PS1_FAILED;
                if(!status && guest_call(0x911ba0,NX_JACKET_WORKER,0,0,0))
                    status=REFRESH_ART_FAILED;
            }
            collection_jacket_refresh_status=status;
            int result = native(XML_LOAD_START, amx, (int[]){16, offset, args[2], args[3], args[4]});
            end_scratch(amx, offset);
            return result;
        }
    }
    /* The old window's fade also holds the new main script. Apply the
     * stock fade override only for Collection's built-in Top Menu return. */
    if (args[0] != 16 || args[1] != 1876 || args[4] != 0 ||
        !library_entry(amx, 0x75ac) || !entry_file(amx, args[1], "$$BUILDIN_TOPMENU$$"))
        return native(XML_LOAD_START, amx, args);
    native(XML_LOAD_SET_OPTION, amx, (int[]){8, 100, 100});
    int result = native(XML_LOAD_START, amx, args);
    native(XML_LOAD_SET_OPTION, amx, (int[]){8, 100, 500});
    return result;
}

static int navigator_attach(void *amx, const int *args)
{
    /* The signed Navigator always appends its final About argument after the
     * shortcuts. A blank XML label still creates a row if that key is present. */
    int *input = address(amx, args[4]);
    if (!input || (unsigned)input[0] <= 255)
        return native(ATTACH_SCRIPT, amx, args);

    unsigned char text[512];
    unsigned size = 0;
    for (; size < sizeof(text); ++size) {
        text[size] = (unsigned)input[size/4] >> ((3-size%4)*8);
        if (!text[size])
            break;
    }
    if (size == sizeof(text))
        return native(ATTACH_SCRIPT, amx, args);

    static const char suffix[] = "=;interval=";
    unsigned start = 0;
    for (unsigned i = 0; i + sizeof(suffix) - 1 <= size; ++i) {
        if (text[i] == ';')
            start = i + 1;
        if (i < start + 4 || text[i] != '=' || text[start] != 'b' ||
            text[start+1] != 't' || text[start+2] != 'n')
            continue;
        unsigned digit = start + 3;
        while (digit < i && text[digit] >= '0' && text[digit] <= '9')
            ++digit;
        unsigned match = 0;
        while (match < sizeof(suffix) - 1 && text[i+match] == suffix[match])
            ++match;
        if (digit != i || match != sizeof(suffix) - 1)
            continue;

        int offset, *buffer;
        if (!begin_scratch(amx, (size+4)/4, &offset, &buffer))
            break;
        unsigned length = 0;
        for (unsigned j = 0; j < start; ++j)
            packed_byte(buffer, &length, text[j]);
        for (unsigned j = i+2; j <= size; ++j)
            packed_byte(buffer, &length, text[j]);
        int result = native(ATTACH_SCRIPT, amx, (int[]){16, args[1], args[2], args[3], offset});
        end_scratch(amx, offset);
        return result;
    }
    return native(ATTACH_SCRIPT, amx, args);
}

/* The grouped XML menus retain the four stock Options rows and append Launch Disc. */
static int grouped_options_attach(void *amx,const int *args)
{
    char parameters[256];
    int offset,*buffer;
    if (args[0]!=16 || args[2]!=864 || amx!=view.script || !view.library_page ||
        !view.ordered_options || !library_cells(amx,args[4],parameters,sizeof(parameters)) ||
        !(options_contains(amx,args[4],"optmenu1") || options_contains(amx,args[4],"optmenu2") ||
          options_contains(amx,args[4],"optmenu4")) || !begin_scratch(amx,TITLE_CELLS,&offset,&buffer))
        return native(ATTACH_SCRIPT,amx,args);
    int result;
    int same=options.phase==OPT_OEM ? options_identity(offset,buffer) : options_bind(view.catalog_count,offset,buffer);
    if (same && settings_group_count()) {
        for (unsigned i=0;parameters[i];++i) {
            if (parameters[i]=='o' && parameters[i+1]=='p' && parameters[i+2]=='t' &&
                parameters[i+3]=='m' && parameters[i+4]=='e' && parameters[i+5]=='n' && parameters[i+6]=='u') {
                parameters[i]='g';
                break;
            }
        }
        literal(buffer,parameters);
        result=native(ATTACH_SCRIPT,amx,(int[]){16,args[1],args[2],args[3],offset});
    } else result=native(ATTACH_SCRIPT,amx,args);
    end_scratch(amx,offset);
    return result;
}
int collection_attach(void *amx, const int *args)
{
    if (args[0] == 16 && args[2] == 32 && args[3] == 760 &&
        next_instruction(amx) == 0x41d4 && find_script(amx, 1516, 25076))
        return navigator_attach(amx, args);
    int category = 0, focus = 0, owner = 0;
    if (args[0] == 16 && find_script(amx, 2788, 89048) &&
        (args[3] == 4892 || args[3] == 6876)) {
        owner = self(amx);
        if (owner > 0 && owner == native(SCENE, amx, (int[]){4, 0}) && valid(amx, args[1])) {
            focus = args[3] == 4892 && entry_file(amx, args[3], "focus");
            category = args[3] == 6876 && entry_file(amx, args[3], "radio_button_v");
        }
    }
    int result = grouped_options_attach(amx,args);
    options_attached(amx, args);
    if ((!category && !focus) || amx == rail.script)
        return result;
    if (early_entry.script != amx || early_entry.owner != owner) {
        early_entry.script = amx;
        early_entry.owner = owner;
        early_entry.category = early_entry.focus = early_entry.focus_gate = 0;
    }
    if (focus) {
        int *object = object_pointer(args[1]);
        if (!object)
            return result;
        early_entry.focus = args[1];
        early_entry.visible = object[0x3c/4];
        early_entry.children = object[0x40/4];
        early_entry.focus_gate = 1;
        ++collection_entry_debug[11];
    } else {
        early_entry.category = args[1];
        ++collection_entry_debug[10];
    }
    native(HIDE, amx, (int[]){4, args[1]});
    native(HIDE_CHILDREN, amx, (int[]){4, args[1]});
    return result;
}

static void remember_visibility(int index)
{
    /* Audited ObjectTable::Get and Object::IsVisible/IsChildrenVisible.
     * Read the exact flags; all mutations use the original native methods. */
    int *object = object_pointer(stock[index].object);
    if (object) {
        stock[index].visible = object[0x3c/4];
        stock[index].children = object[0x40/4];
    }
}

static int create_stock(void *amx, const int *args, unsigned entry)
{
    int object = native(entry, amx, args);
    forget(object);
    if (object <= 0 || !find_script(amx, 2788, 89048))
        return object;
    if (entry == CREATE_NULL && amx == view.script && view.launching && args[0] == 4) {
        unsigned cip = next_instruction(amx);
        /* Keep the signed error, wait and optional launch notice roots out of
         * the hidden Carousel tree while List retains the selected row. */
        if (cip == 0x14994 || cip == 0x14bbc || cip == 0x14d80)
            return object;
    }
    int parent = args[1];
    if (parent != native(DISP_2D, amx, (int[]){4, 0}) &&
        parent != native(SCENE, amx, (int[]){4, 0}))
        return object;
    int owner = self(amx);
    if ((options.bridge || options.phase == OPT_OEM) &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner)
        owner = view.owner; /* Hidden stock-option clones share presentation ownership. */
    for (int i = 0; i < STOCK_ROOTS; ++i) {
        if (stock[i].object && valid(amx, stock[i].object))
            continue;
        stock[i].owner = owner;
        stock[i].object = object;
        stock[i].saved = 0;
        if (owner == view.owner && (view.phase == LIST || view.phase == ENTER_LIST ||
                                    view.phase == LEAVING_LIST)) {
            remember_visibility(i);
            stock[i].saved = 1;
            native(HIDE, amx, (int[]){4, object});
            native(HIDE_CHILDREN, amx, (int[]){4, object});
        }
        return object;
    }
    ++collection_debug[4];
    return object;
}

int collection_null(void *amx, const int *args)
{
    if (options.phase == OPT_OEM && amx == view.script && next_instruction(amx) == 0x47c4 &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner) {
        int *frame = address(amx, word((unsigned char *)amx + AMX_FRAME*4));
        if (frame && frame[1] == 0xb7a4) {
            /* The signed caller remembers the stock action code. Restore the
             * visible Nexus row when it rebuilds the popup after that action. */
            frame[6] = options.cursor;
            options.popup = native(CREATE_NULL, amx, args);
            forget(options.popup);
            return options.popup;
        }
    }
    return create_stock(amx, args, CREATE_NULL);
}
int collection_label(void *amx, const int *args) { return create_stock(amx, args, CREATE_LABEL); }
int collection_plain_label(void *amx, const int *args) { return create_stock(amx, args, CREATE_PLAIN_LABEL); }
int collection_plane(void *amx, const int *args) { return create_stock(amx, args, CREATE_PLANE); }
int collection_hermite(void *amx, const int *args) { return create_stock(amx, args, CREATE_HERMITE); }

static int visibility(void *amx, const int *args, unsigned entry, int children, int visible)
{
    if (visible && settings.stock_focus && args[1] == view.focus_visual &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner)
        return 0;
    if (options.dialog && args[1] == view.focus_visual && native(SCENE, amx, (int[]){4, 0}) == view.owner)
        return native(entry, amx, args);
    if (visible && early_entry.owner > 0 &&
        (args[1] == early_entry.category ||
         (early_entry.focus_gate && args[1] == early_entry.focus)) &&
        native(SCENE, amx, (int[]){4, 0}) == early_entry.owner) {
        ++collection_entry_debug[12];
        return 0;
    }
    if (visible && view.entry_handled && (args[1] == view.category ||
        (args[1] == view.focus_visual && view.focus == view.category)) &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner)
        return 0; /* Physical Disc is selected on Top Menu, not this sidebar. */
    if (view.phase == LEAVING_LIST && visible && args[1] == view.focus_visual &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner)
        return 0;
    if (view.phase == LIST || (view.phase == ENTER_LIST && view.transition_step) ||
        (view.phase == LEAVING_LIST && native(SCENE, amx, (int[]){4, 0}) == view.owner)) {
        for (int i = 0; i < STOCK_ROOTS; ++i) {
            if (stock[i].object != args[1] || stock[i].owner != view.owner)
                continue;
            if (children)
                stock[i].children = visible;
            else
                stock[i].visible = visible;
            if (visible)
                return 0;
            break;
        }
    }
    return native(entry, amx, args);
}
int collection_show(void *amx, const int *args) { return visibility(amx, args, SHOW, 0, 1); }
int collection_hide(void *amx, const int *args) { return visibility(amx, args, HIDE, 0, 0); }
int collection_show_children(void *amx, const int *args) { return visibility(amx, args, SHOW_CHILDREN, 1, 1); }
int collection_hide_children(void *amx, const int *args) { return visibility(amx, args, HIDE_CHILDREN, 1, 0); }

int collection_system(void *amx, const int *args)
{
    if (options.phase && args[0] == 8 && args[1] == 500 &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner) {
        if (options.bridge || options.phase == OPT_OEM) return native(SET_SYSTEM, amx, args);
        return native(SET_SYSTEM, amx, (int[]){8, 500, 3});
    }
    if (view.eligible && view.phase != SUSPENDED && args[0] == 8 && args[1] == 500 &&
        args[2] != 0 && native(SCENE, amx, (int[]){4, 0}) == view.owner) {
        int owner = self(amx);
        if (owner == view.owner || owner == view.album || owner == view.category) {
            if (view.footer_owned)
                view.footer_base = args[2];
            int mask = args[2] | 8;
            if ((view.list && view.count == 0) ||
                (view.entry_handled && view.library_page && view.catalog_count == 0))
                mask &= ~5;
            if (view.jump.heading)
                mask &= ~12;
            return native(SET_SYSTEM, amx, (int[]){8, 500, mask});
        }
    }
    return native(SET_SYSTEM, amx, args);
}

static void stock_show(void *amx, int show)
{
    int count = 0;
    for (int i = 0; i < STOCK_ROOTS; ++i) {
        if (stock[i].owner != view.owner || !valid(amx, stock[i].object))
            continue;
        if (show && !stock[i].saved)
            continue;
        native(show && stock[i].visible ? SHOW : HIDE, amx, (int[]){4, stock[i].object});
        native(show && stock[i].children ? SHOW_CHILDREN : HIDE_CHILDREN, amx, (int[]){4, stock[i].object});
        ++count;
    }
    collection_debug[13] = count;
}

/* Color is not inherited from parent objects in PSBBN. Fade each visible
 * descendant through Object::SetColor, preserving its exact original RGBA. */
static void remember_fade_node(int *object, int handle)
{
    if (!object)
        return;
    for (int i = 0; i < fade_count; ++i)
        if (handle ? fade_nodes[i].handle == handle :
            (!fade_nodes[i].handle && fade_nodes[i].object == object))
            return;
    if (fade_count >= FADE_NODES) {
        ++collection_debug[4];
        return;
    }
    int index = fade_count++;
    fade_nodes[index].object = object;
    fade_nodes[index].handle = handle;
    for (int i = 0; i < 4; ++i)
        fade_nodes[index].rgba[i] = object[0x1e0/4+i];
}

static void remember_fade_tree(int *object, unsigned depth)
{
    if (!object || depth > 16 || fade_count >= FADE_NODES)
        return;
    int before = fade_count;
    remember_fade_node(object, 0);
    if (fade_count == before)
        return;
    if (!object[0x40/4])
        return;
    uintptr_t first = (unsigned)object[0x1c/4], end = (unsigned)object[0x20/4];
    if (end < first || (end-first) % 4 || (end-first)/4 > 1024)
        return;
    for (; first < end && fade_count < FADE_NODES; first += 4) {
        int *child = (void *)(uintptr_t)*(unsigned *)first;
        remember_fade_tree(child, depth + 1);
    }
}

static void apply_fade(int opacity_bits)
{
    volatile int retained_opacity = opacity_bits;
    for (int i = 0; i < fade_count; ++i) {
        /* Artwork may replace a plane/placeholder while a fade is running.
         * Resolve its generation-bearing native handle before using a pointer. */
        if (fade_nodes[i].handle && object_pointer(fade_nodes[i].handle) != fade_nodes[i].object)
            continue;
        int rgba[4] __attribute__((aligned(16)));
        for (int j = 0; j < 4; ++j)
            rgba[j] = fade_nodes[i].rgba[j];
        union { int bits; float value; } alpha = {rgba[3]};
        union { int bits; float value; } opacity = {retained_opacity};
        rgba[3] = real(alpha.value * opacity.value);
        guest_call(OBJECT_COLOR, fade_nodes[i].object, (uintptr_t)rgba, 0, 0);
    }
}

static void capture_carousel(void *amx)
{
    fade_count = 0;
    for (int i = 0; i < STOCK_ROOTS; ++i) {
        if (stock[i].owner != view.owner || !valid(amx, stock[i].object))
            continue;
        remember_visibility(i);
        stock[i].saved = 1;
        int *object = object_pointer(stock[i].object);
        if (object)
            for (int j = 0; j < 4; ++j)
                stock[i].rgba[j] = object[0x1e0/4+j];
        remember_fade_tree(object, 0);
    }
    collection_debug[12] = fade_count;
}

static void capture_list(void *amx)
{
    int objects[ROWS + 4] = {view.glow, view.cover, view.missing, view.counter};
    for (int i = 0; i < ROWS; ++i)
        objects[4+i] = view.rows[i];
    for (unsigned i = 0; i < sizeof(objects)/sizeof(objects[0]); ++i)
        if (valid(amx, objects[i]))
            remember_fade_node(object_pointer(objects[i]), objects[i]);
}

static float fade_progress(unsigned now, unsigned duration)
{
    unsigned elapsed = now - view.transition_start;
    if (elapsed >= duration)
        return 1;
    float t = (float)elapsed / duration;
    return t * t * (3.0f - 2.0f * t);
}

static void stock_restore(void *amx)
{
    stock_show(amx, 1);
    for (int i = 0; i < STOCK_ROOTS; ++i) {
        if (stock[i].owner == view.owner && stock[i].saved && valid(amx, stock[i].object)) {
            native(SET_COLOR, amx, (int[]){20, stock[i].object,
                stock[i].rgba[0], stock[i].rgba[1], stock[i].rgba[2], stock[i].rgba[3]});
            stock[i].saved = 0;
        }
    }
}

static void get_pos(void *amx, int object, int saved[3], int offset, int *buffer)
{
    native(GET_POSITION, amx, (int[]){20, object, offset, offset+4, offset+8, 0});
    for (int i = 0; i < 3; ++i)
        saved[i] = buffer[i];
}

static int pose_near(void *amx, int object, const int expected[3], float delta,
                     int offset, int *buffer)
{
    int got[3];
    get_pos(amx, object, got, offset, buffer);
    for (int i = 0; i < 3; ++i) {
        union { int bits; float value; } a = {got[i]}, b = {expected[i]};
        float difference = a.value - b.value - (i == 0 ? delta : 0);
        if (difference < -.02f || difference > .02f)
            return 0;
    }
    return 1;
}

static void camera_restore(void *amx)
{
    /* This transition never changes camera/target transforms or animations. */
    (void)amx;
    view.camera_saved = 0;
}

static void jump_close(void *amx)
{
    if (!view.jump.heading)
        return;
    destroy(amx, &view.jump.heading);
    destroy(amx, &view.jump.backdrop);
    for (int group = 0; group < JUMP_GROUPS; ++group)
        destroy(amx, &view.jump.letters[group]);
    if (view.phase == LIST) {
        destroy(amx, &view.missing); /* show_art recreates it if the cover is unavailable. */
        view.missing_kind = 0;
    }
    int mask = native(GET_SYSTEM, amx, (int[]){4, 500});
    native(SET_SYSTEM, amx, (int[]){8, 500, mask | view.jump.footer});
}

static __attribute__((noinline)) void jump_clear(void *amx)
{
    jump_close(amx);
    view.jump.show_hint = 0;
    view.jump.pending = 0;
    view.jump.release = 0;
}

static void footer(void *amx, int active, int offset, int *buffer)
{
    int mask = native(GET_SYSTEM, amx, (int[]){4, 500});
    if (active) {
        if (!view.footer_owned) {
            buffer[0] = 0;
            native(GET_SYSTEM_TEXT, amx, (int[]){12, 503, offset, 64});
            unpack(buffer, 64);
            for (int i = 0; i < 64; ++i)
                view.footer_original[i] = buffer[i];
            view.footer_bit = mask & 8;
            view.footer_base = mask;
            view.footer_owned = 1;
        }
        int kind = view.list ? 2 : 1;
        if (kind != view.footer_kind) {
            literal(buffer, view.list ? "Collection" : "List");
            native(SET_SYSTEM_TEXT, amx, (int[]){8, 503, offset});
            view.footer_kind = kind;
        }
        int desired = mask | 8;
        if ((view.list && view.count == 0) ||
            (view.entry_handled && view.library_page && view.catalog_count == 0))
            desired &= ~5;
        if (view.jump.heading)
            desired &= ~12;
        if (mask != desired)
            native(SET_SYSTEM, amx, (int[]){8, 500, desired});
    } else if (view.footer_owned) {
        for (int i = 0; i < 64; ++i)
            buffer[i] = view.footer_original[i];
        native(SET_SYSTEM_TEXT, amx, (int[]){8, 503, offset});
        native(SET_SYSTEM, amx, (int[]){8, 500, view.footer_base});
        view.footer_owned = view.footer_kind = 0;
    }
    collection_debug[20] = native(GET_SYSTEM, amx, (int[]){4, 500});
}

static void leave_list(void *amx, int resume)
{
    jump_clear(amx);
    selector_hide(amx);
    if (valid(amx, view.root))
        native(HIDE, amx, (int[]){4, view.root});
    apply_fade(real(1));
    fade_count = 0;
    native(HIDE_CHILDREN, amx, (int[]){4, view.root});
    camera_restore(amx);
    stock_restore(amx);
    clear_rows(amx);
    view.list = resume;
    view.phase = resume ? SUSPENDED : COLLECTION;
    view.resume_pose = resume;
    view.wait_valid = 0;
    collection_debug[15] = view.phase;
    collection_debug[30] = view.camera_pos[0];
    view.enter_pending = 0;
    int offset, *buffer;
    if (begin_scratch(amx, TITLE_CELLS, &offset, &buffer)) {
        footer(amx, 0, offset, buffer);
        end_scratch(amx, offset);
    }
}

static void back_from_list(int from_album)
{
    void *amx = view.script;
    jump_clear(amx);
    /* The signed album still hands focus to the category before its Back.
     * Keep the carousel hidden until the scene is released by Top Menu. */
    view.phase = LEAVING_LIST;
    view.eligible = view.enter_pending = 0;
    view.return_top_pending = from_album && amx != rail.script;
    if (amx == rail.script) rail.release = 1;
    collection_debug[15] = view.phase;
    selector_hide(amx);
    if (valid(amx, view.root)) {
        native(HIDE, amx, (int[]){4, view.root});
        native(HIDE_CHILDREN, amx, (int[]){4, view.root});
    }
    if (valid(amx, view.focus_visual)) {
        native(HIDE, amx, (int[]){4, view.focus_visual});
        native(HIDE_CHILDREN, amx, (int[]){4, view.focus_visual});
    }
    int offset, *buffer;
    if (begin_scratch(amx, TITLE_CELLS, &offset, &buffer)) {
        footer(amx, 0, offset, buffer);
        end_scratch(amx, offset);
    }
}

static int same_pose(const int a[3], const int b[3])
{
    for (int i = 0; i < 3; ++i) {
        union { int bits; float value; } x = {a[i]}, y = {b[i]};
        float difference = x.value - y.value;
        if (difference < -.0005f || difference > .0005f)
            return 0;
    }
    return 1;
}

static void transition(void *amx, int entering, int offset, int *buffer)
{
    (void)offset; (void)buffer;
    view.transition_start = collection_ticks();
    view.transition_step = 0;
    if (entering) {
        view.camera = native(CAMERA, amx, (int[]){4, 0});
        int *data = address(amx, 0);
        view.target = data[2036/4];
        get_pos(amx, view.camera, view.camera_pos, offset, buffer);
        if (valid(amx, view.target))
            get_pos(amx, view.target, view.target_pos, offset, buffer);
        view.camera_saved = 1;
        int root = presentation_root(amx);
        position(amx, root, 0, 0);
        native(HIDE, amx, (int[]){4, root});
        native(HIDE_CHILDREN, amx, (int[]){4, root});
        capture_carousel(amx);
        view.phase = ENTER_LIST;
        ++collection_debug[16];
    } else {
        fade_count = 0;
        capture_list(amx);
        view.phase = EXIT_LIST;
        ++collection_debug[17];
    }
    view.list = entering;
    collection_debug[15] = view.phase;
}

static void advance_transition(void *amx, unsigned now)
{
    if (view.phase != ENTER_LIST && view.phase != EXIT_LIST)
        return;
    collection_debug[10] = view.transition_step;
    collection_debug[26] = now;
    collection_debug[27] = view.transition_start;
    int entering = view.phase == ENTER_LIST;
    unsigned duration = entering ? CAROUSEL_FADE_TICKS : LIST_FADE_TICKS;
    if (view.transition_step)
        duration = entering ? LIST_FADE_TICKS : CAROUSEL_FADE_TICKS;
    int complete = (unsigned)(now - view.transition_start) >= duration;
    float progress = fade_progress(now, duration);
    int incoming_alpha = real(progress);
    int outgoing_alpha = real(1 - progress);
    if (!view.transition_step) {
        if (!entering)
            capture_list(amx);
        apply_fade(outgoing_alpha);
        if (!complete)
            return;
        if (entering) {
            stock_show(amx, 0);
            apply_fade(real(1)); /* restore saved colors while the carousel is hidden */
            fade_count = 0;
            capture_list(amx);
            apply_fade(0);
            native(SHOW, amx, (int[]){4, view.root});
            native(SHOW_CHILDREN, amx, (int[]){4, view.root});
        } else {
            native(HIDE, amx, (int[]){4, view.root});
            native(HIDE_CHILDREN, amx, (int[]){4, view.root});
            apply_fade(real(1));
            fade_count = 0;
            stock_show(amx, 1);
            for (int i = 0; i < STOCK_ROOTS; ++i)
                if (stock[i].owner == view.owner && stock[i].saved && valid(amx, stock[i].object))
                    remember_fade_tree(object_pointer(stock[i].object), 0);
            apply_fade(0);
        }
        view.transition_step = 1;
        view.transition_start = now;
        return;
    }
    if (entering)
        capture_list(amx);
    apply_fade(incoming_alpha);
    if (!complete)
        return;
    fade_count = 0;
    if (entering) {
        view.phase = LIST;
    } else {
        leave_list(amx, 0);
    }
}

static int request_list_selection(void *amx, int selected, int next)
{
    native(SEND_MESSAGE, amx, (int[]){24, view.album, option("SLCT"), next, 0, 0, 0});
    collection_debug[28] = next;
    ++collection_debug[29];
    /* The signed controller owns selection. Repaint only after it confirms. */
    int confirmed = native(GET_PUBVAR, amx, (int[]){8, view.album, SELECT_NAME});
    return confirmed == next ? confirmed : selected;
}

static int list_selection(void *amx, int selected, int count, unsigned held, unsigned pressed, unsigned now)
{
    unsigned direction = held & LIST_DIRECTIONS;
    int step = ((direction & (DOWN | RIGHT)) != 0) - ((direction & (UP | LEFT)) != 0);
    int edge = (pressed & LIST_DIRECTIONS) != 0;
    if (view.phase != LIST || selected < 0 || !step)
        return selected;
    if (edge)
        view.repeat_at = now + 22;
    else if ((int)(now - view.repeat_at) < 0)
        return selected;
    else
        view.repeat_at = now + 6;
    int next = selected + step;
    if (next < 0 || next >= count)
        return selected;
    return request_list_selection(amx, selected, next);
}

#include "list_letter_jump.inc"

static void refresh_notice(void *amx)
{
    if(view.refresh_notice){
        if(collection_ticks()-view.refresh_notice_since>=360)
            destroy(amx,&view.refresh_notice);
        return;
    }
    const char *message=refresh_error(collection_jacket_refresh_status);
    int offset,*buffer;
    if(!message||!begin_scratch(amx,64,&offset,&buffer))return;
    int parent=native(DISP_2D,amx,(int[]){4,0});
    view.refresh_notice=label_under(amx,parent,42,64,15);
    if(view.refresh_notice){
        literal(buffer,message);
        text(amx,view.refresh_notice,offset);
        view.refresh_notice_since=collection_ticks();
        collection_jacket_refresh_status=0;
    }
    end_scratch(amx,offset);
}

static void collection_frame(void *amx)
{
    int *data = address(amx, 0);
    if (!data || data[CATEGORY_MENU] <= 0)
        return;
    int owner = self(amx);
    if (owner <= 0)
        return;
    ++collection_debug[3];
    if (view.script != amx || view.owner != owner) {
        sonic_launch.script = 0;
        options_reset();
        selector_reset();
        settings_reset();
        square_reset();
        volatile unsigned char *bytes = (volatile unsigned char *)&view;
        for (unsigned i = 0; i < sizeof(view); ++i)
            bytes[i] = 0;
        for (unsigned i = 0; i < 32; ++i)
            artwork_debug[i] = 0;
        for (unsigned i = 0; i < 32; ++i)
            list_layout_debug[i] = 0;
        view.script = amx;
        view.owner = owner;
        view.selected = view.artwork = -2;
        view.cover_target = -2;
        view.count = -1;
        view.glow_attempted = 1; /* Stock focus resource is already resident. */
    }
    view.category = data[CATEGORY_MENU];
    view.album = data[ALBUM_MENU];
    view.focus = data[CURSOR_MANAGER];
    view.ordered_options = amx == rail.script;
    if (view.phase == LEAVING_LIST) {
        if (!view.ordered_options || view.focus != view.category) return;
        leave_list(amx, 0);
    }
    if (view.ordered_options && rail.rebuild == 2 && view.focus == view.category) {
        rail.rebuild = 0;
        rail.dirty = 1;
        native(SEND_MESSAGE, amx, (int[]){24, view.owner, option("CHNG"), 1, 0, 0, 0});
        return;
    }
    view.focus_visual = data[2044/4];
    int count = data[ALBUM_COUNT];
    view.catalog_count = count;
    view.library_page = data[ALBUM_TYPE] == 0;
    if(view.library_page && (view.refresh_notice||collection_jacket_refresh_status))refresh_notice(amx);
    if (view.library_page && view.album > 0 && count > 0 && !square_album) {
        square_album = view.album;
        square_count = count;
    } else if (square_album && (!view.library_page || view.album != square_album || count != square_count)) {
        square_stale = 1;
    }
    int collection_selected = view.focus == view.category &&
        native(GET_PUBVAR, amx, (int[]){8, view.category, CURSOR_NAME}) == 0;
    collection_entry_debug[4] = data[ALBUM_TYPE];
    collection_entry_debug[5] = view.focus;
    collection_entry_debug[6] = view.category;
    collection_entry_debug[7] = view.album;
    /* One original category-confirm on scene entry. Never repeat after Back,
     * an Options return, or during a modal clone. Empty libraries stay empty.
     * Disc uses the original physical-media checks and no-disc notice. */
    if (!view.ordered_options && !view.entry_handled && view.focus == view.category &&
        data[ALBUM_TYPE] >= 0 && data[ALBUM_TYPE] <= 1 &&
        native(GET_PUBVAR, amx, (int[]){8, view.category, CURSOR_NAME}) == data[ALBUM_TYPE]) {
        view.entry_handled = 1;
        view.enter_pending = data[ALBUM_TYPE] == 1 || count > 0;
        collection_entry_debug[8] = view.enter_pending;
    }
    if (view.entry_handled) {
        if (!view.sidebar_hidden && early_entry.script == amx && early_entry.owner == owner &&
            early_entry.focus_gate && early_entry.focus == view.focus_visual) {
            view.focus_visible = early_entry.visible;
            view.focus_children = early_entry.children;
            view.sidebar_hidden = 1;
            ++collection_entry_debug[13];
        }
        native(HIDE, amx, (int[]){4, view.category});
        native(HIDE_CHILDREN, amx, (int[]){4, view.category});
        if (view.focus == view.category && valid(amx, view.focus_visual)) {
            if (!view.sidebar_hidden) {
                int *object = object_pointer(view.focus_visual);
                if (object) {
                    view.focus_visible = object[0x3c/4];
                    view.focus_children = object[0x40/4];
                    view.sidebar_hidden = 1;
                }
            }
            native(HIDE, amx, (int[]){4, view.focus_visual});
            native(HIDE_CHILDREN, amx, (int[]){4, view.focus_visual});
        } else if (view.sidebar_hidden) {
            native(view.focus_visible ? SHOW : HIDE, amx, (int[]){4, view.focus_visual});
            native(view.focus_children ? SHOW_CHILDREN : HIDE_CHILDREN, amx, (int[]){4, view.focus_visual});
            view.sidebar_hidden = 0;
            if (early_entry.script == amx && early_entry.owner == owner)
                early_entry.focus_gate = 0;
            ++collection_entry_debug[14];
        }
    }
    view.eligible = data[ALBUM_TYPE] == 0 && count >= 0 &&
        ((!view.ordered_options && collection_selected) || (view.album > 0 && view.focus == view.album));
    int offset, *buffer;
    if (!begin_scratch(amx, TITLE_CELLS, &offset, &buffer))
        return;
    if (settings.page) {
        if (!settings.carousel) {
            for (int i = 0; i < 4; ++i) buffer[i] = 0;
            native(PAD_STATE, amx, (int[]){20, offset, offset+4, offset+8, offset+12, -1});
            settings_frame(amx, (unsigned)buffer[0], offset, buffer);
        }
        end_scratch(amx, offset);
        return;
    }
    if (options.phase) {
        int selected = count && valid(amx, view.album) ?
            native(GET_PUBVAR, amx, (int[]){8, view.album, SELECT_NAME}) : -1;
        if (selected >= -1 && selected < count) {
            show_rows(amx, selected, count, offset, buffer);
            show_art(amx, selected, count, offset, buffer, 0);
        }
        for (int i = 0; i < 4; ++i) buffer[i] = 0;
        native(PAD_STATE, amx, (int[]){20, offset, offset+4, offset+8, offset+12, -1});
        unsigned held = (unsigned)buffer[0];
        options_frame(amx, held, offset, buffer);
        collection_debug[5] = view.focus;
        collection_debug[6] = view.category;
        collection_debug[7] = view.album;
        collection_debug[8] = count;
        collection_debug[14] = view.root;
        collection_debug[15] = view.phase;
        collection_debug[20] = native(GET_SYSTEM, amx, (int[]){4, 500});
        end_scratch(amx, offset);
        return;
    }
    if (!view.eligible) {
        if (view.phase != COLLECTION && view.phase != SUSPENDED)
            leave_list(amx, 0);
        else
            jump_clear(amx);
        footer(amx, 0, offset, buffer);
        end_scratch(amx, offset);
        return;
    }
    for (int i = 0; i < 4; ++i)
        buffer[i] = 0;
    native(PAD_STATE, amx, (int[]){20, offset, offset+4, offset+8, offset+12, -1});
    unsigned held = buffer[0] & (LIST_DIRECTIONS | SQUARE | R1 | CONFIRM | CANCEL | OPTIONS);
    unsigned pressed = held & ~view.buttons_down;
    view.buttons_down = held;
    if (view.phase == SUSPENDED) {
        if (view.focus == view.album || collection_selected || count == 0) {
            view.phase = WAIT_LIST;
            view.enter_pending = count && view.focus == view.category;
            view.wait_valid = 0;
        } else {
            view.list = 0;
            view.phase = COLLECTION;
        }
    }
    unsigned now = collection_ticks();
    if (view.phase == COLLECTION) {
        int consumed = jump_frame(amx, 0, count, held, pressed, now, offset, buffer);
        if (!consumed && (pressed & SQUARE)) {
            jump_clear(amx);
            view.list = 1;
            view.phase = WAIT_LIST;
            view.wait_valid = 0;
            view.enter_pending = count && view.focus == view.category;
        }
    } else if ((pressed & SQUARE) && view.phase == LIST && !view.jump.heading &&
               !view.jump.pending && !view.jump.release && !(pressed & R1)) {
        jump_clear(amx);
        transition(amx, 0, offset, buffer);
    }
    if (view.phase == WAIT_LIST && !view.enter_pending && (view.focus == view.album || count == 0)) {
        int camera = native(CAMERA, amx, (int[]){4, 0});
        int target = data[2036/4];
        int ready;
        if (view.resume_pose) {
            ready = pose_near(amx, camera, view.camera_pos, 0, offset, buffer) &&
                (!valid(amx, target) || pose_near(amx, target, view.target_pos, 0, offset, buffer));
        } else {
            int camera_pos[3], target_pos[3] = {0, 0, 0};
            get_pos(amx, camera, camera_pos, offset, buffer);
            if (valid(amx, target))
                get_pos(amx, target, target_pos, offset, buffer);
            if (!view.wait_valid || !same_pose(camera_pos, view.wait_camera) || !same_pose(target_pos, view.wait_target)) {
                for (int i = 0; i < 3; ++i) {
                    view.wait_camera[i] = camera_pos[i];
                    view.wait_target[i] = target_pos[i];
                }
                view.wait_since = collection_ticks();
                view.wait_valid = 1;
            }
            ready = (unsigned)(collection_ticks() - view.wait_since) >= 8;
        }
        collection_debug[11] = native(ANIM_STATE, amx, (int[]){8, camera, 0});
        if (ready) {
            if (view.resume_pose) {
                view.camera_saved = 1;
                camera_restore(amx);
                view.resume_pose = 0;
            }
            transition(amx, 1, offset, buffer);
        }
    }
    if (view.phase == ENTER_LIST || view.phase == LIST || view.phase == EXIT_LIST) {
        int selected = count ? native(GET_PUBVAR, amx, (int[]){8, view.album, SELECT_NAME}) : -1;
        if (selected >= -1 && selected < count) {
            unsigned direction = held & LIST_DIRECTIONS;
            int consumed = view.phase == LIST && jump_frame(amx, &selected, count, held, pressed, now, offset, buffer);
            if (!consumed)
                selected = list_selection(amx, selected, count, held, pressed, now);
            show_rows(amx, selected, count, offset, buffer);
            unsigned scheduling = view.phase == LIST ? (direction ? ART_ADVANCING : ART_PREFETCH) : 0;
            if (!view.jump.heading)
                show_art(amx, selected, count, offset, buffer, scheduling);
        }
    }
    advance_transition(amx, now);
    if (view.phase == LIST && view.count > 0 && view.selected >= view.window_start)
        selector_label(amx, view.rows[view.selected-view.window_start], offset, buffer);
    else
        selector_hide(amx);
    footer(amx, 1, offset, buffer);
    collection_debug[5] = view.focus;
    collection_debug[6] = view.category;
    collection_debug[7] = view.album;
    collection_debug[8] = count;
    collection_debug[14] = view.root;
    collection_debug[15] = view.phase;
    collection_debug[18] = view.camera;
    collection_debug[19] = view.target;
    if (valid(amx, view.camera)) {
        int pos[3];
        get_pos(amx, view.camera, pos, offset, buffer);
        collection_debug[30] = pos[0];
        collection_debug[31] = view.camera_pos[0];
    }
    if (view.phase == LIST) {
        int visible = 0;
        for (int i = 0; i < STOCK_ROOTS; ++i) {
            if (stock[i].owner == view.owner && valid(amx, stock[i].object)) {
                int *object = object_pointer(stock[i].object);
                visible += object && (object[15] || object[16]);
            }
        }
        collection_debug[9] = visible;
    }
    end_scratch(amx, offset);
}

static void collection_rail_message(void *amx, const int *args, int received)
{
    if (amx != rail.script || next_instruction(amx) != 0x8a0c || !rail_scene(amx)) return;
    int *data = address(amx, 0);
    if (!data) return;
    if (rail.initial) {
        data[ALBUM_FOCUS_PENDING] = 0; /* Suppress the constructor's deferred focus. */
        rail.initial = 0;
    }
    if (!received || data[CURSOR_MANAGER] != data[CATEGORY_MENU]) return;
    int *message = address(amx, args[1]);
    int *target = address(amx, args[2]);
    if (!message || !target || *message != option("CHNG") || (*target != 0 && *target != 1)) return;
    int favorites = *target;
    *target = 0; /* Use the signed Collections album path for both rail rows. */
    if (rail.favorites != favorites || rail.dirty) {
        rail.favorites = favorites;
        rail.dirty = 0;
        rail.reload_only = 1;
        /* The signed category switch compares the old mode first, then writes
         * the requested mode before looking up resources or rebuilding rows. */
        data[ALBUM_TYPE] = -1;
        square_reset();
        clear_art_cache(amx);
    }
}

int collection_receive(void *amx, const int *args)
{
    ++collection_debug[0];
    collection_debug[1] = args[0];
    collection_debug[2] = (unsigned)(uintptr_t)amx;
    int result = native(RECV_MESSAGE, amx, args);
#if NEXUS_NAVIGATOR_SHUTDOWN
    navigator_shutdown_poll();
#endif
    navigator_reopen();
    logo_frame(amx);
    if (args[0] == 20) {
        if (!result && next_instruction(amx) == 0x22ec && find_script(amx, 1180, 21448))
            jump_footer_frame(amx);
        collection_rail_message(amx, args, result);
        settings_popup_item(amx, args, result);
        if (amx == view.script && view.phase == LIST && next_instruction(amx) == 0x8a0c) {
            /* The main loop sees PUSH/RRGT before entering the signed launch
             * routine. Its next poll also marks return from an aborted launch. */
            int *message = result ? address(amx, args[1]) : 0;
            int *action = result ? address(amx, args[3]) : 0;
            int launching = message && action && *message == option("PUSH") &&
                *action == option("RRGT") && view.album > 0 && view.focus == view.album;
            if (view.launching && !launching) {
                native(SET_SYSTEM, amx, (int[]){8, 500, view.launch_pad_mask});
            } else if (launching && !view.launching) {
                view.launch_pad_mask = native(GET_SYSTEM, amx, (int[]){4, 500});
                jump_clear(amx);
                selector_hide(amx);
            }
            view.launching = launching;
        }
        if (!result) settings_focus_received(amx);
        if (!result && find_script(amx, 2788, 89048) &&
            (!view.launching || (next_instruction(amx) == 0x8a0c &&
             native(SCENE, amx, (int[]){4, 0}) != view.owner)) &&
            (options.phase != OPT_OEM || amx != view.script || next_instruction(amx) == 0x8a0c))
            collection_frame(amx);
    }
    return result;
}

static void confirm_category_entry(void *amx, const int *args)
{
    if ((view.enter_pending || view.return_top_pending) && view.focus == view.category &&
        self(amx) == view.category && find_script(amx, 1132, 11300)) {
        int *level = address(amx, args[1]);
        int *edge = address(amx, args[2]);
        if (level && edge) {
            int button = view.return_top_pending ? CANCEL : CONFIRM;
            *level |= button;
            *edge |= button;
            view.enter_pending = 0;
            if (view.return_top_pending)
                ++collection_entry_debug[9];
            else
                ++collection_entry_debug[3];
            view.return_top_pending = 0;
        }
    }
}

int collection_pad(void *amx, const int *args)
{
    settings_save_poll();
    int result = native(PAD_STATE, amx, args);
    if (args[0] != 20)
        return result;
#if NEXUS_NAVIGATOR_SHUTDOWN
    navigator_shutdown_poll();
    if (shutdown_state.phase >= SHUTDOWN_DRAIN) {
        options_zero_pad(amx, args);
        return result;
    }
#endif
#if NEXUS_STOCK_REFRESH
    stock_refresh_pad(amx, args);
#elif NEXUS_MUSIC_REFRESH
    music_complete_page(amx, args);
#endif
    if (view.launching && native(SCENE, amx, (int[]){4, 0}) == view.owner) {
        int owner = self(amx);
        if (owner == view.album || owner == view.category)
            options_zero_pad(amx, args);
        return result;
    }
    if (jump_owns_pad(amx, args)) {
        options_zero_pad(amx, args);
        return result;
    }
    if (options_pad(amx, args))
        return result;
    if (settings_popup_pad(amx, args))
        return result;
    if (settings.page && native(SCENE, amx, (int[]){4, 0}) == view.owner) {
        int owner = self(amx);
        if (owner == view.album || owner == view.category) {
            options_zero_pad(amx, args);
            return result;
        }
    }
    if (view.phase == LEAVING_LIST) {
        int owner = self(amx);
        if ((owner == view.album || owner == view.category) &&
            native(SCENE, amx, (int[]){4, 0}) == view.owner) {
            options_zero_pad(amx, args);
            confirm_category_entry(amx, args);
        }
        return result;
    }
    if (view.ordered_options && rail_scene(amx)) {
        int owner = self(amx);
        int *level = address(amx, args[1]), *edge = address(amx, args[2]);
        if (owner == view.category && rail.release) {
            if (level && !(*level & CANCEL)) rail.release = 0;
            for (int i = 1; i <= 4; ++i) {
                int *buttons = address(amx, args[i]);
                if (buttons) *buttons &= ~CANCEL;
            }
        }
        if (rail.rebuild == 1 && owner == view.album && view.focus == view.album &&
            (view.phase == LIST || (view.phase == COLLECTION && !valid(amx, settings.popup))) &&
            level && edge && !*level && !*edge &&
            (native(GET_SYSTEM, amx, (int[]){4, 500}) & 4)) {
            if (view.phase == LIST) back_from_list(1);
            rail.rebuild = 2;
            rail.release = 1;
            *level = *edge = CANCEL;
            return result;
        }
    }
    if (!view.eligible) {
        confirm_category_entry(amx, args);
        return result;
    }
    int owner = self(amx);
    if (owner != view.category && owner != view.album)
        return result;
    int *edge = address(amx, args[2]);
    if (view.phase == LIST && owner == view.focus && edge && (*edge & CANCEL)) {
        back_from_list(owner == view.album);
        for (int i = 1; i <= 4; ++i) {
            int *buttons = address(amx, args[i]);
            if (buttons)
                *buttons &= CANCEL;
        }
        return result;
    }
    if (view.phase == COLLECTION && edge && owner == view.album && (*edge & CANCEL)) {
        jump_clear(view.script);
        if (view.ordered_options) rail.release = 1;
        else view.return_top_pending = 1;
    }
    int empty = (view.phase == LIST && view.count == 0) ||
        (view.entry_handled && view.library_page && view.catalog_count == 0);
    if (empty && edge)
        *edge &= ~(CONFIRM | 0x1000);
    if (view.phase == LIST && edge && (*edge & OPTIONS)) {
        leave_list(view.script, 1);
        view.eligible = 0;
    } else if (view.phase == COLLECTION && edge &&
        ((*edge & 0x1000) || (owner == view.category && (*edge & 0x4000)) ||
         (owner == view.album && (*edge & CONFIRM)))) {
        jump_clear(view.script);
        int offset, *buffer;
        if (begin_scratch(view.script, TITLE_CELLS, &offset, &buffer)) {
            footer(view.script, 0, offset, buffer);
            end_scratch(view.script, offset);
        }
        view.eligible = 0;
    }
    unsigned mask = SQUARE;
    if (view.phase == WAIT_LIST || view.phase == ENTER_LIST || view.phase == EXIT_LIST)
        mask = 0xffff;
    else if (view.phase == LIST)
        mask |= UP | DOWN | LEFT | RIGHT | CANCEL; /* The focused controller's Back is handled above. */
    if (empty)
        mask |= CONFIRM | 0x1000;
    for (int i = 1; i <= 4; ++i) {
        int *buttons = address(amx, args[i]);
        if (buttons)
            *buttons &= ~mask;
    }
    confirm_category_entry(amx, args);
    return result;
}
