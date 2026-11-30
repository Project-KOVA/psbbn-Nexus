/* Header logo: mode 2 uses original-size textures, without CROP/scale.
 * Mode 1 retains the failed atlas experiment for its historical build path. */
enum { LOGO_OG, LOGO_SHIMMER, LOGO_GLOW, LOGO_BOTH };
#if NEXUS_LOGO_EFFECTS == 2
static const char logo_state_path[] = "/opt0/bn/nexus/logo/static-selected";
#else
static const char logo_state_path[] = "/opt0/bn/nexus/logo/selected";
#endif
static struct {
    void *script;
    int object, owner, scene, loaded, mode, frame, nexus, og, glow[16], glow_ready;
} logo_state;

#if NEXUS_LOGO_EFFECTS == 2
static __attribute__((noinline)) int collection_logo_load_og(void)
{
    /* Original PIC entry requires t9: use the same wrapper as other natives. */
    return guest_call(0x5b29e8, (void *)"/opt0/bn/nexus/logo/og.tm2", 0, 0, 0);
}
static __attribute__((noinline)) int collection_logo_load_glow(const char *path)
{
    return guest_call(0x5b29e8,(void *)path,0,0,0);
}
static int logo_prepare_glow(void)
{
    if (logo_state.glow_ready) return logo_state.glow_ready > 0;
    for (int frame=0; frame<16; ++frame) {
        if (!logo_state.glow[frame]) {
            char path[] = "/opt0/bn/nexus/logo/glow00.tm2";
            path[sizeof(path)-7] = '0'+frame/10;
            path[sizeof(path)-6] = '0'+frame%10;
            int texture = collection_logo_load_glow(path);
            logo_state.glow[frame] = texture > 0 ? texture : -1;
        }
        if (logo_state.glow[frame] < 0) { logo_state.glow_ready = -1; return 0; }
    }
    logo_state.glow_ready = 1;
    return 1;
}
static int logo_og_texture(void)
{
    if (!logo_state.og) {
        int texture = collection_logo_load_og();
        logo_state.og = texture > 0 ? texture : -1;
    }
    return logo_state.og > 0 ? logo_state.og ^ (int)0x89f974c3 : 0;
}
#endif

static int logo_preference(void)
{
    if (!logo_state.loaded) {
        unsigned char data[6] = {0};
        int size = read_title_state(logo_state_path, data, sizeof(data));
        logo_state.mode = LOGO_BOTH;
        if (size == 5 && data[0] == 'N' && data[1] == 'X' &&
            data[2] == 'L' && data[3] == '1' && data[4] <= LOGO_BOTH)
            logo_state.mode = data[4];
        logo_state.loaded = 1;
    }
    return logo_state.mode;
}

static int logo_save(int mode)
{
    if (mode < LOGO_OG || mode > LOGO_BOTH) return 0;
    unsigned char data[] = {'N', 'X', 'L', '1', mode};
    if (!save_title_state(logo_state_path, data, sizeof(data))) return 0;
    logo_state.mode = mode;
    logo_state.loaded = 1;
    logo_state.frame = -1;
    return 1;
}

#if NEXUS_LOGO_EFFECTS != 2
static int logo_atlas_frame(int mode, unsigned ticks)
{
    if (mode == LOGO_OG) return 0;
    unsigned sweep = ticks % 1200;
    if ((mode == LOGO_SHIMMER || mode == LOGO_BOTH) && sweep < 100)
        return (mode == LOGO_BOTH ? 34 : 18) + sweep * 16 / 100;
    if (mode == LOGO_GLOW || mode == LOGO_BOTH)
        return 2 + ticks % 400 * 16 / 400;
    return 1;
}
#endif

static void logo_bind(void *amx, const int *args)
{
    if (!NEXUS_LOGO_EFFECTS || args[0] != 16 || !args[2] || !find_script(amx, 1180, 21448)) return;
    int resource = native(IMG_RESOURCE, amx, (int[]){4, 27});
    if (!resource || resource != args[2]) return;
    logo_state.script = amx;
    logo_state.object = args[1];
    logo_state.owner = self(amx);
    logo_state.scene = native(SCENE, amx, (int[]){4, 0});
    logo_state.nexus = args[2];
    logo_state.frame = -1;
}

static void logo_frame(void *amx)
{
    if (logo_state.script != amx || !logo_state.object) return;
    if (!find_script(amx, 1180, 21448) || self(amx) != logo_state.owner ||
        native(SCENE, amx, (int[]){4, 0}) != logo_state.scene || !valid(amx, logo_state.object)) {
        logo_state.object = 0;
        return;
    }
#if NEXUS_LOGO_EFFECTS == 2
    int mode = logo_preference();
    int frame = mode == LOGO_GLOW && logo_prepare_glow() ?
        2+(collection_ticks()%400)/25 : mode != LOGO_OG;
    if (frame == logo_state.frame) return;
    int texture = frame >= 2 ? logo_state.glow[frame-2] ^ (int)0x89f974c3 :
        frame ? logo_state.nexus : logo_og_texture();
    if (!texture) return;
    native(SET_TEXTURE, amx, (int[]){16, logo_state.object, texture, 0, -1});
#else
    int frame = logo_atlas_frame(logo_preference(), collection_ticks());
    if (frame == logo_state.frame) return;
    int offset, *buffer;
    if (!begin_scratch(amx, 4, &offset, &buffer)) return;
    buffer[0] = real((frame / 2) * (32.0f / 800));
    buffer[1] = real(175.0f / 512);
    buffer[2] = real(32.0f / 800);
    native(SET_SCALE, amx, (int[]){16, logo_state.object, real(175), real(32), real(1)});
    native(SET_OPTION_FLOAT, amx, (int[]){24, logo_state.object, option("CROP"),
                                        real((frame % 2) * .5f), offset, offset+4, offset+8});
    end_scratch(amx, offset);
#endif
    logo_state.frame = frame;
}

static const char *logo_label(int mode)
{
    if (NEXUS_LOGO_EFFECTS == 2) return mode == LOGO_OG ? "OG" : mode == LOGO_GLOW ? "Breathing Glow" : "Nexus";
    static const char *const names[] = {"OG", "Silver Shimmer", "Breathing Glow", "Shimmer + Glow"};
    return names[mode];
}

static const char *logo_marked_label(int mode)
{
    if (NEXUS_LOGO_EFFECTS == 2) return mode == LOGO_OG ? "OG *" : mode == LOGO_GLOW ? "Breathing Glow *" : "Nexus *";
    static const char *const marked[] = {"OG *", "Silver Shimmer *", "Breathing Glow *", "Shimmer + Glow *"};
    return marked[mode];
}

/* Called only after the signed Top Menu's interactive caller is verified. */
static int logo_apply_item(void *amx, int id)
{
#if NEXUS_LOGO_EFFECTS == 2
    if (entry_file(amx, id, "NEXUS-LOGO-STATIC")) return logo_save(LOGO_BOTH) ? 1 : -1;
    if (entry_file(amx, id, "NEXUS-LOGO-GLOW")) return logo_prepare_glow() && logo_save(LOGO_GLOW) ? 1 : -1;
    if (entry_file(amx, id, "NEXUS-LOGO-OG"))
        return logo_og_texture() && logo_save(LOGO_OG) ? 1 : -1;
    return 0;
#else
    static const char *const ids[] = {"NEXUS-LOGO-OG", "NEXUS-LOGO-SHIMMER", "NEXUS-LOGO-GLOW", "NEXUS-LOGO-BOTH"};
    for (int mode = LOGO_OG; mode <= LOGO_BOTH; ++mode)
        if (entry_file(amx, id, ids[mode])) return logo_save(mode) ? 1 : -1;
    return 0;
#endif
}
