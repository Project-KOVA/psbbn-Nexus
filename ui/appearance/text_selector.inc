/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Original signed focus controller, explicitly anchored to a rendered label. */
static struct { int object, target; } text_selector;
volatile unsigned text_selector_debug[8];

static void selector_reset(void)
{
    text_selector.object = text_selector.target = 0;
    for (int i = 0; i < 8; ++i) text_selector_debug[i] = 0;
}

static void selector_hide(void *amx)
{
    if (valid(amx, text_selector.object)) native(HIDE, amx, (int[]){4, text_selector.object});
    text_selector_debug[2] = 0;
}

static void selector_label(void *amx, int target, int offset, int *buffer)
{
    if (!valid(amx, target)) { selector_hide(amx); return; }
    if (!text_selector.object) {
        int parent = native(SCENE, amx, (int[]){4, 0});
        int object = native(CREATE_PLANE, amx, (int[]){4, parent});
        if (object <= 0) return;
        forget(object);
        int tex = native(IMG_RESOURCE, amx, (int[]){4, 10});
        if (!tex) { native(DESTROY, amx, (int[]){4, object}); return; }
        texture(amx, object, tex);
        set_option(amx, object, "ALPH", 2);
        set_option(amx, object, "ZSRT", 2);
        literal(buffer, "focus"); buffer[16] = 0;
        native(ATTACH_SCRIPT, amx, (int[]){16, object, offset+64, offset, offset+64});
        text_selector.object = object;
        text_selector_debug[3] = tex;
    }
    if (text_selector.target != target) {
        /* LABL selects GetOptionP(RECT), not the targetless floating mode.
         * Retain the original controller's 150 ms motion and enabled pulse. */
        native(SEND_MESSAGE, amx, (int[]){24, text_selector.object, option("FOC0"), target, option("LABL"), 0, real(.5f)});
        /* Same 60/60 expansion used by the pinned label_item controller. */
        native(SEND_MESSAGE, amx, (int[]){24, text_selector.object, option("FOC1"), real(60), real(60), real(150), 1});
        native(SEND_MESSAGE, amx, (int[]){24, text_selector.object, option("FOC2"), 1, 0, 0, 0});
        text_selector.target = target;
        ++text_selector_debug[4];
    }
    native(SHOW, amx, (int[]){4, text_selector.object});
    text_selector_debug[0] = text_selector.object;
    text_selector_debug[1] = target;
    text_selector_debug[2] = 1;
}
