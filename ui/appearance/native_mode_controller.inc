/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Scene ownership, native camera transitions, footer, and exclusive input. */
static int *object_pointer(int id)
{
    return (void *)(uintptr_t)(unsigned)guest_call(GET_OBJECT, (void *)(uintptr_t)id, 0, 0, 0);
}

static void get_pos(void *amx, int object, int saved[3], int offset, int *buffer);
#include "text_selector.inc"
#include "game_settings_store.inc"
#include "list_options.inc"
#include "game_settings_panel.inc"

/* The verified AMX interpreter saves the next code offset and the frame
 * offset before a native call. The current frame stores its return address
 * at +4 and its first argument at +12. Gate the exact signed entry sites. */
enum { AMX_CIP = 4, AMX_FRAME = 5, AMX_STACK = 8, AMX_STACK_TOP = 9 };

static int library_entry(void *amx, unsigned next_pc)
{
    if (word((unsigned char *)amx + AMX_CIP*4) != next_pc ||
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
    /* The first Collection load already opens the saved SQLite catalog after
     * this import. A later rebuild call has a different AMX instruction. */
    return !args[0] && library_entry(amx, 0xf6ec) ? 0 : native(IMPORT_START, amx, args);
}

int collection_import_status(void *amx, const int *args)
{
    return !args[0] && library_entry(amx, 0xf704) ? 0 : native(IMPORT_STATUS, amx, args);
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

int collection_xml_load(void *amx, const int *args)
{
    if (args[0] == 16 && !args[4] && entry_file(amx, args[1], JACKET_REFRESH_URI)) {
        int offset, *buffer;
        if (begin_scratch(amx, 64, &offset, &buffer)) {
            literal(buffer, "file:/opt0/bn/script/game/game.xml");
            collection_jacket_refresh_status = guest_call(0x911ba0, (void *)NX_JACKET_WORKER, 0, 0, 0);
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

int collection_attach(void *amx, const int *args)
{
    int category = 0, focus = 0, owner = 0;
    if (args[0] == 16 && find_script(amx, 2788, 89048) &&
        (args[3] == 4892 || args[3] == 6876)) {
        owner = self(amx);
        if (owner > 0 && owner == native(SCENE, amx, (int[]){4, 0}) && valid(amx, args[1])) {
            focus = args[3] == 4892 && entry_file(amx, args[3], "focus");
            category = args[3] == 6876 && entry_file(amx, args[3], "radio_button_v");
        }
    }
    int result = native(ATTACH_SCRIPT, amx, args);
    options_attached(amx, args);
    if (!category && !focus)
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
    int parent = args[1];
    if (parent != native(DISP_2D, amx, (int[]){4, 0}) &&
        parent != native(SCENE, amx, (int[]){4, 0}))
        return object;
    int owner = self(amx);
    if (options.bridge && native(SCENE, amx, (int[]){4, 0}) == view.owner)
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

int collection_null(void *amx, const int *args) { return create_stock(amx, args, CREATE_NULL); }
int collection_label(void *amx, const int *args) { return create_stock(amx, args, CREATE_LABEL); }
int collection_plain_label(void *amx, const int *args) { return create_stock(amx, args, CREATE_PLAIN_LABEL); }
int collection_plane(void *amx, const int *args) { return create_stock(amx, args, CREATE_PLANE); }
int collection_hermite(void *amx, const int *args) { return create_stock(amx, args, CREATE_HERMITE); }

static int visibility(void *amx, const int *args, unsigned entry, int children, int visible)
{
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
        if (options.bridge) return native(SET_SYSTEM, amx, args);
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
    int objects[ROWS + 6] = {view.heading, view.glow, view.cover, view.disc, view.missing, view.counter};
    for (int i = 0; i < ROWS; ++i)
        objects[6+i] = view.rows[i];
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
    selector_hide(amx);
    if (valid(amx, view.root))
        native(HIDE, amx, (int[]){4, view.root});
    apply_fade(real(1));
    fade_count = 0;
    native(HIDE_CHILDREN, amx, (int[]){4, view.root});
    camera_restore(amx);
    stock_restore(amx);
    clear_rows(amx);
    if (!view.rotation_paused) {
        view.hidden_since = collection_ticks();
        view.rotation_paused = 1;
    }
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
    /* The signed album still hands focus to the category before its Back.
     * Keep the carousel hidden until the scene is released by Top Menu. */
    view.phase = LEAVING_LIST;
    view.eligible = view.enter_pending = 0;
    view.return_top_pending = from_album;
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
        if (view.rotation_paused) {
            view.rotation_start += collection_ticks() - view.hidden_since;
            view.rotation_paused = 0;
        }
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
        options_reset();
        selector_reset();
        settings_reset();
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
        view.disc_artwork = view.cover_target = -2;
        view.count = -1;
        view.rotation_start = collection_ticks();
        view.glow_attempted = 1; /* Stock focus resource is already resident. */
    }
    view.category = data[CATEGORY_MENU];
    view.album = data[ALBUM_MENU];
    view.focus = data[CURSOR_MANAGER];
    if (view.phase == LEAVING_LIST)
        return;
    view.focus_visual = data[2044/4];
    int count = data[ALBUM_COUNT];
    view.catalog_count = count;
    view.library_page = data[ALBUM_TYPE] == 0;
    int collection_selected = view.focus == view.category &&
        native(GET_PUBVAR, amx, (int[]){8, view.category, CURSOR_NAME}) == 0;
    collection_entry_debug[4] = data[ALBUM_TYPE];
    collection_entry_debug[5] = view.focus;
    collection_entry_debug[6] = view.category;
    collection_entry_debug[7] = view.album;
    /* One original category-confirm on scene entry. Never repeat after Back,
     * an Options return, or during a modal clone. Empty libraries stay empty.
     * Disc uses the original physical-media checks and no-disc notice. */
    if (!view.entry_handled && view.focus == view.category &&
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
        (collection_selected || (view.album > 0 && view.focus == view.album));
    int offset, *buffer;
    if (!begin_scratch(amx, TITLE_CELLS, &offset, &buffer))
        return;
    if (settings.page) {
        for (int i = 0; i < 4; ++i) buffer[i] = 0;
        native(PAD_STATE, amx, (int[]){20, offset, offset+4, offset+8, offset+12, -1});
        settings_frame(amx, (unsigned)buffer[0], offset, buffer);
        end_scratch(amx, offset);
        return;
    }
    if (options.phase) {
        int selected = count && valid(amx, view.album) ?
            native(GET_PUBVAR, amx, (int[]){8, view.album, SELECT_NAME}) : -1;
        if (selected >= -1 && selected < count) {
            show_rows(amx, selected, count, offset, buffer);
            show_art(amx, selected, count, offset, buffer);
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
        footer(amx, 0, offset, buffer);
        end_scratch(amx, offset);
        return;
    }
    for (int i = 0; i < 4; ++i)
        buffer[i] = 0;
    native(PAD_STATE, amx, (int[]){20, offset, offset+4, offset+8, offset+12, -1});
    unsigned held = buffer[0] & (UP | DOWN | LEFT | RIGHT | SQUARE);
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
    if ((pressed & SQUARE) && view.phase == COLLECTION) {
        view.list = 1;
        view.phase = WAIT_LIST;
        view.wait_valid = 0;
        view.enter_pending = count && view.focus == view.category;
    } else if ((pressed & SQUARE) && view.phase == LIST) {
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
    unsigned now = collection_ticks();
    if (view.phase == ENTER_LIST || view.phase == LIST || view.phase == EXIT_LIST) {
        int selected = count ? native(GET_PUBVAR, amx, (int[]){8, view.album, SELECT_NAME}) : -1;
        if (selected >= -1 && selected < count) {
            show_rows(amx, selected, count, offset, buffer);
            show_art(amx, selected, count, offset, buffer);
            unsigned direction = held & (UP | DOWN | LEFT | RIGHT);
            int step = ((direction & (DOWN | RIGHT)) != 0) - ((direction & (UP | LEFT)) != 0);
            int edge = (pressed & (UP | DOWN | LEFT | RIGHT)) != 0;
            if (edge)
                view.repeat_at = now + 32;
            if (view.phase == LIST && selected >= 0 && step &&
                (edge || (direction && (int)(now-view.repeat_at) >= 0))) {
                int next = selected + step;
                if (next >= 0 && next < count) {
                    native(SEND_MESSAGE, amx, (int[]){24, view.album, option("SLCT"), next, 0, 0, 0});
                    collection_debug[28] = next;
                    ++collection_debug[29];
                }
                if (!edge)
                    view.repeat_at = now + 10;
            }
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

int collection_receive(void *amx, const int *args)
{
    ++collection_debug[0];
    collection_debug[1] = args[0];
    collection_debug[2] = (unsigned)(uintptr_t)amx;
    int result = native(RECV_MESSAGE, amx, args);
    if (!result && args[0] == 20 && find_script(amx, 2788, 89048))
        collection_frame(amx);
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
    int result = native(PAD_STATE, amx, args);
    if (args[0] != 20)
        return result;
    if (options_pad(amx, args))
        return result;
    if (settings_carousel_pad(amx, args))
        return result;
    if (view.phase == LEAVING_LIST) {
        int owner = self(amx);
        if ((owner == view.album || owner == view.category) &&
            native(SCENE, amx, (int[]){4, 0}) == view.owner) {
            options_zero_pad(amx, args);
            confirm_category_entry(amx, args);
        }
        return result;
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
    if (view.phase == COLLECTION && edge && owner == view.album && (*edge & CANCEL))
        view.return_top_pending = 1;
    int empty = (view.phase == LIST && view.count == 0) ||
        (view.entry_handled && view.library_page && view.catalog_count == 0);
    if (empty && edge)
        *edge &= ~(CONFIRM | 0x1000);
    if (view.phase == LIST && edge && (*edge & (CONFIRM | OPTIONS))) {
        leave_list(view.script, (*edge & OPTIONS) != 0);
        view.eligible = 0;
    } else if (view.phase == COLLECTION && edge &&
        ((*edge & 0x1000) || (owner == view.category && (*edge & 0x4000)) ||
         (owner == view.album && (*edge & CONFIRM)))) {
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
