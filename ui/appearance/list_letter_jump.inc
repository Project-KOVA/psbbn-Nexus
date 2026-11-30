/* Index the current saved album on demand. Indices are in signed catalog order. */
static int title_initial(const int *title)
{
    unsigned i = 0;
    while (i < TITLE_CELLS - 1 && (title[i] == ' ' || title[i] == '\t'))
        ++i;
    int c = title[i];
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return c >= 'A' && c <= 'Z' ? c - 'A' : JUMP_GROUPS - 1;
}

static void jump_index(void *amx, int selected, int count, int offset, int *buffer)
{
    for (int group = 0; group < JUMP_GROUPS; ++group)
        view.jump.first[group] = -1;
    for (int row = 0; row < count; ++row) {
        buffer[0] = 0;
        native(GET_TITLE_DATA, amx, (int[]){16, row, TITLE_COLUMN, offset, TITLE_CELLS});
        unpack(buffer, TITLE_CELLS);
        int group = title_initial(buffer);
        if (view.jump.first[group] < 0) view.jump.first[group] = row;
        if (row == selected) view.jump.cursor = group;
    }
}

static void jump_letter(void *amx, int group, int offset, int *buffer)
{
    int object = view.jump.letters[group];
    if (!object) return;
    int chosen = group == view.jump.cursor;
    int letter = group < 26 ? 'A' + group : '#';
    buffer[0] = chosen ? '[' : letter;
    buffer[1] = chosen ? letter : 0;
    buffer[2] = ']';
    buffer[3] = 0;
    text(amx, object, offset);
    if (chosen) color(amx, object, 1, 1, 1);
    else if (view.jump.first[group] >= 0) color(amx, object, .77f, .83f, .92f);
    else color(amx, object, .43f, .47f, .55f);
}

static int jump_root(void *amx)
{
    if (!view.jump.root) {
        int parent = native(DISP_2D, amx, (int[]){4, 0});
        view.jump.root = native(CREATE_NULL, amx, (int[]){4, parent});
        forget(view.jump.root);
    }
    return view.jump.root;
}

static void jump_open(void *amx, int selected, int count, int offset, int *buffer)
{
    jump_index(amx, selected, count, offset, buffer);
    int root = jump_root(amx);
    int carousel = view.phase == COLLECTION;
    /* Create the Carousel panel before its labels so its overlay layer draws first. */
    if (carousel) {
        view.jump.backdrop = plane_under(amx, root, 320, 222, 248, 178, 3);
        if (!view.jump.backdrop) return;
        color(amx, view.jump.backdrop, .04f, .07f, .14f);
    }
    int x = carousel ? 232 : 420;
    view.jump.heading = label_under(amx, root, x, 162, 16);
    if (!view.jump.heading) {
        destroy(amx, &view.jump.backdrop);
        return;
    }
    view.jump.album = view.album;
    view.jump.count = count;
    view.jump.footer = native(GET_SYSTEM, amx, (int[]){4, 500}) & 12;
    literal(buffer, "Jump to letter");
    text(amx, view.jump.heading, offset);
    for (int group = 0; group < JUMP_GROUPS; ++group) {
        int object = label_under(amx, root, x + 8 + 24 * (group % JUMP_COLUMNS),
                                 196 + 25 * (group / JUMP_COLUMNS), 14);
        if (!object) {
            jump_close(amx);
            return;
        }
        view.jump.letters[group] = object;
        set_option(amx, object, "HALN", 1);
        jump_letter(amx, group, offset, buffer);
    }
    if (!carousel) {
        if (view.cover) native(HIDE, amx, (int[]){4, view.cover});
        if (view.missing) native(HIDE, amx, (int[]){4, view.missing});
    }
}

static int jump_neighbor(int cursor, int step)
{
    for (int group = cursor + step; group >= 0 && group < JUMP_GROUPS; group += step)
        if (view.jump.first[group] >= 0) return group;
    return cursor;
}

static int jump_available(void *amx, int count)
{
    return count > 1 && view.eligible && view.album > 0 && view.focus == view.album &&
           !options.phase && !options.latch && !settings.page &&
           (view.phase == LIST || (view.phase == COLLECTION && !valid(amx, settings.popup)));
}

static int jump_selected(void *amx, const int *selected)
{
    return selected ? *selected : native(GET_PUBVAR, amx, (int[]){8, view.album, SELECT_NAME});
}

static int jump_frame(void *amx, int *selected, int count, unsigned held, unsigned pressed,
                      unsigned now, int offset, int *buffer)
{
    if (!jump_available(amx, count)) {
        jump_clear(amx);
        return 0;
    }
    view.jump.show_hint = 0;
    view.jump.release &= held;
    if (view.jump.album != view.album || view.jump.count != count) {
        jump_close(amx);
        view.jump.pending = 0;
    }
    if (view.jump.pending) {
        view.jump.release |= held;
        if (jump_selected(amx, selected) + 1 == view.jump.pending || now - view.jump.requested_at >= 40)
            view.jump.pending = 0;
    }
    if (view.jump.pending || view.jump.release) return 1;

    if (!view.jump.heading) {
        if (!(pressed & R1)) {
            view.jump.show_hint = 1;
            return 0;
        }
        int current = jump_selected(amx, selected);
        if (current >= 0 && current < count) jump_open(amx, current, count, offset, buffer);
        return 1;
    }

    if (pressed & (CONFIRM | CANCEL | R1)) {
        int next = view.jump.first[view.jump.cursor];
        if ((pressed & CONFIRM) && !(pressed & (CANCEL | R1))) {
            int current = jump_selected(amx, selected);
            int confirmed = current == next ? current : request_list_selection(amx, current, next);
            if (selected) *selected = confirmed;
            if (confirmed != next) {
                view.jump.pending = next + 1;
                view.jump.requested_at = now;
            }
        }
        jump_close(amx);
        view.jump.release = held;
    } else {
        int step = pressed & LEFT ? -1 : pressed & RIGHT ? 1 :
                   pressed & UP ? -JUMP_COLUMNS : pressed & DOWN ? JUMP_COLUMNS : 0;
        if (step) {
            int previous = view.jump.cursor;
            view.jump.cursor = jump_neighbor(previous, step);
            if (previous != view.jump.cursor) {
                jump_letter(amx, previous, offset, buffer);
                jump_letter(amx, view.jump.cursor, offset, buffer);
            }
        }
    }
    return 1;
}

static int jump_owns_pad(void *amx, const int *args)
{
    if (view.phase != LIST && view.phase != COLLECTION) return 0;
    int *edge = address(amx, args[2]);
    if (!view.jump.heading && !view.jump.pending && !view.jump.release &&
        !(edge && (*edge & R1))) return 0;
    if (!jump_available(view.script, view.catalog_count)) return 0;
    int owner = self(amx);
    return (owner == view.album || owner == view.category) && native(SCENE, amx, (int[]){4, 0}) == view.owner;
}

/* Signed system/fg.bnx creates the face-button objects under its own footer.
 * The main scene draws before it, so the hint lives in that same foreground. */
static struct {
    void *script;
    int parent, root, visible;
} jump_help;

/* Keep this callback compact so the wallpaper code still fits in the RX segment. */
static __attribute__((noinline,optimize("Os"))) void jump_footer_frame(void *amx)
{
    enum { FG_FOOTER = 60/4, FG_BACK_ICON = 76/4, FG_SQUARE_LABEL = 96/4,
           FG_BUTTON_MASK = 140/4, R1_TEXTURE = 26, ZSORT_OVERLAY = 3 };
    int *data = view.jump.show_hint ? address(amx, 0) : 0;
    if (!data || (data[FG_BUTTON_MASK] & 10) != 10) {
        if (jump_help.script == amx && jump_help.visible) {
            native(HIDE_CHILDREN, amx, (int[]){4, jump_help.root});
            jump_help.visible = 0;
        }
        return;
    }
    if (!data[FG_FOOTER]) return;
    int parent = data[FG_FOOTER];
    if (jump_help.script != amx || jump_help.parent != parent) {
        jump_help.script = amx;
        jump_help.parent = parent;
        jump_help.root = jump_help.visible = 0;
    }
    /* The foreground creates both stock children once and keeps them for
     * the footer parent's lifetime. View transitions clear the hint first. */
    if (jump_help.visible || !data[FG_BACK_ICON] || !data[FG_SQUARE_LABEL]) return;
    int offset, *buffer;
    if (!begin_scratch(amx, 8, &offset, &buffer)) return;
    int back[3], square[3];
    get_pos(amx, data[FG_BACK_ICON], back, offset, buffer);
    get_pos(amx, data[FG_SQUARE_LABEL], square, offset, buffer);
    buffer[0] = buffer[1] = buffer[3] = 0;
    native(GET_OPTION_PACKET, amx, (int[]){16, data[FG_SQUARE_LABEL], option("RECT"), offset, 5});
    union { int bits; float value; } back_x = {back[0]}, square_x = {square[0]}, y = {back[1]};
    /* GetOptionP(RECT) returns the label's bearings and width in 26.6 units. */
    float left = square_x.value + (buffer[1] + buffer[3]) * (1.0f / 64) + 8;
    float right = back_x.value - 20;
    const float width = 76;
    if (buffer[0] && right - left >= width) {
        if (!jump_help.root) {
            int tex = native(IMG_RESOURCE, amx, (int[]){4, R1_TEXTURE});
            if (tex) {
                jump_help.root = native(CREATE_NULL, amx, (int[]){4, parent});
                /* Draw the stock R1 plane after the caption's layer. */
                int icon = plane_under(amx, jump_help.root, 22, 0, 32.0f * 30 / 25, 30, ZSORT_OVERLAY);
                int label = icon ? native(CREATE_LABEL, amx, (int[]){4, jump_help.root}) : 0;
                if (!label) {
                    destroy(amx, &jump_help.root);
                } else {
                    /* Keep the R1 lettering and glow from the 57x37 stock
                     * texture. The skip glyph starts at column 41. */
                    texture(amx, icon, tex);
                    buffer[0] = real(6.0f / 37);
                    buffer[1] = real(32.0f / 57);
                    buffer[2] = real(25.0f / 37);
                    native(SET_OPTION_FLOAT, amx, (int[]){24, icon, option("CROP"), real(6.0f / 57),
                                                         offset, offset+4, offset+8});
                    position(amx, label, 39, 2);
                    set_option(amx, label, "FSIZ", 14);
                    set_option(amx, label, "VALN", 1);
                    set_option(amx, label, "ALPH", 2);
                    native(SET_COLOR, amx, (int[]){20, label, real(1), real(1), real(1), real(.7f)});
                    literal(buffer, "A-Z");
                    text(amx, label, offset);
                }
            }
        }
        if (jump_help.root) {
            position(amx, jump_help.root, (left + right - width) * .5f, y.value);
            native(SHOW_CHILDREN, amx, (int[]){4, jump_help.root});
            jump_help.visible = 1;
        }
    }
    end_scratch(amx, offset);
}
