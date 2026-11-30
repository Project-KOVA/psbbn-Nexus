/* The signed album item still drives size, texture assignment and fades. */
enum { SQUARE_SLOTS = 3, SQUARE_JOBS = 8, SQUARE_PATH = 72 };
static struct {
    char path[SQUARE_PATH];
    int texture, width, height, pending;
    unsigned age;
} square_cache[SQUARE_SLOTS];
static struct {
    void *script;
    int owner, slot, hit;
} square_jobs[SQUARE_JOBS];
static unsigned square_clock;
static int square_album, square_count, square_stale;

static void square_reset(void)
{
    for (int i = 0; i < SQUARE_SLOTS; ++i) {
        /* The retired scene's master script owns its remaining keeps. */
        square_cache[i].texture = square_cache[i].pending = 0;
        square_cache[i].age = 0;
        square_cache[i].path[0] = 0;
    }
    for (int i = 0; i < SQUARE_JOBS; ++i)
        square_jobs[i].script = 0;
    square_clock = 0;
    square_album = square_count = square_stale = 0;
}

static int square_context(void *amx, unsigned site)
{
    return view.script && view.library_page && view.album > 0 &&
        word((unsigned char *)amx + AMX_CIP*4) == site && find_script(amx, 1108, 9920) &&
        native(SCENE, amx, (int[]){4, 0}) == view.owner;
}

static int square_path(void *amx, int offset, char path[SQUARE_PATH])
{
    unsigned source = (unsigned)offset, top = word((unsigned char *)amx + AMX_STACK_TOP*4);
    if ((source & 3) || source >= top ||
        !jacket_cells(address(amx, offset), (top-source)/4, path))
        return 0;
    const char *name = path;
    if (ps1_jacket_path(path,1)) return 1;
    if (art_prefix(&name,"file:" NX_JACKET_CACHE "/current/")) {
        char key[12], id[12];
        for (unsigned i = 0; i < 11; ++i) {
            if (!name[i]) return 0;
            id[i] = name[i];
        }
        id[11] = 0;
        name += 11;
        return nx_jacket_id(id, key) && art_prefix(&name, ".png") && !*name;
    }
    if (!art_prefix(&name,"pfs:/"))
        return 0;
    while (*name && *name != '/') ++name;
    return art_prefix(&name, "/res/jkt_001.png") && !*name;
}

static void square_drop(int job)
{
    --square_cache[square_jobs[job].slot].pending;
    square_jobs[job].script = 0;
}

static int square_job(void *amx)
{
    int owner = self(amx);
    for (int i = 0; i < SQUARE_JOBS; ++i)
        if (square_jobs[i].script == amx && square_jobs[i].owner == owner) return i;
    return -1;
}

int carousel_img_start(void *amx, const int *args)
{
    if (args[0] != 24 || !square_context(amx, 0x1ac4))
        return native(IMG_START, amx, args);
    int owner = self(amx), job = -1;
    for (int i = 0; i < SQUARE_JOBS; ++i) {
        if (square_jobs[i].script &&
            (square_jobs[i].owner == owner || !valid(view.script, square_jobs[i].owner)))
            square_drop(i);
        if (!square_jobs[i].script) job = i;
    }
    char path[SQUARE_PATH];
    if (view.phase != COLLECTION || !square_album || square_album != view.album ||
        !square_count || square_count != view.catalog_count || square_stale) {
        /* A catalog change disables new cache hits while existing handoffs
         * finish. The next scene gets a fresh cache. */
        return native(IMG_START, amx, args);
    }
    if (job < 0 || owner <= 0 || args[2] != 256 || args[3] != 256 || args[4] != 0 ||
        args[5] != 100 || args[6] != 0 || !square_path(amx, args[1], path))
        return native(IMG_START, amx, args);

    int slot = -1, hit = 0;
    for (int i = 0; i < SQUARE_SLOTS; ++i) {
        const char *key = square_cache[i].path;
        unsigned n = 0;
        while (path[n] && path[n] == key[n]) ++n;
        if (path[n] == key[n]) {
            if (!square_cache[i].texture) return native(IMG_START, amx, args);
            slot = i;
            hit = 1;
            break;
        }
        if (!square_cache[i].pending &&
            (slot < 0 || square_cache[i].age < square_cache[slot].age))
            slot = i;
    }
    if (slot < 0) return native(IMG_START, amx, args);
    if (!hit) {
        if (square_cache[slot].texture)
            native(IMG_RELEASE, view.script, (int[]){4, square_cache[slot].texture});
        square_cache[slot].texture = 0;
        for (unsigned i = 0; (square_cache[slot].path[i] = path[i]); ++i) {}
    }
    square_cache[slot].age = ++square_clock;
    ++square_cache[slot].pending;
    square_jobs[job].script = amx;
    square_jobs[job].owner = owner;
    square_jobs[job].slot = slot;
    square_jobs[job].hit = hit;
    return hit ? 0 : native(IMG_START, amx, args);
}

int carousel_img_sync(void *amx, const int *args)
{
    int job = square_context(amx, 0x1bfc) ? square_job(amx) : -1;
    if (job >= 0 && square_jobs[job].hit) return 1;
    int result = native(IMG_SYNC, amx, args);
    if (job >= 0 && result < 0) {
        square_cache[square_jobs[job].slot].path[0] = 0;
        square_drop(job);
    }
    return result;
}

int carousel_img_width(void *amx, const int *args)
{
    int job = square_context(amx, 0x1cb8) ? square_job(amx) : -1;
    if (job >= 0 && square_jobs[job].hit) return square_cache[square_jobs[job].slot].width;
    return native(IMG_ORG_WIDTH, amx, args);
}

int carousel_img_height(void *amx, const int *args)
{
    int job = square_context(amx, 0x1cf4) ? square_job(amx) : -1;
    if (job >= 0 && square_jobs[job].hit) return square_cache[square_jobs[job].slot].height;
    return native(IMG_ORG_HEIGHT, amx, args);
}

int carousel_img_texture(void *amx, const int *args)
{
    int job = square_context(amx, 0x1d30) ? square_job(amx) : -1;
    if (job < 0) return native(IMG_TEX, amx, args);
    int slot = square_jobs[job].slot;
    int texture = square_cache[slot].texture;
    if (!square_jobs[job].hit) {
        texture = native(IMG_TEX, amx, args);
        if (texture) {
            square_cache[slot].width = native(IMG_ORG_WIDTH, amx, (int[]){0});
            square_cache[slot].height = native(IMG_ORG_HEIGHT, amx, (int[]){0});
            native(IMG_KEEP, view.script, (int[]){4, texture});
            square_cache[slot].texture = texture;
        } else {
            square_cache[slot].path[0] = 0;
            square_drop(job);
        }
    }
    return texture;
}

int carousel_apply_texture(void *amx, const int *args)
{
    if (NEXUS_OEM_GAME_SETTINGS && args[0] == 16) {
        unsigned site = next_instruction(amx);
        /* These signed calls bind resource 10 to the Navigator and Top Menu
         * label selectors. Top Menu subgroups use the same label controller. */
        if ((site == 0x1360 && find_script(amx, 1516, 25076)) ||
            (site == 0x1644 && find_script(amx, 2644, 64976))) {
            int tex = menu_accent_texture(menu_read_accent());
            if (tex) return native(SET_TEXTURE, amx, (int[]){16, args[1], tex, args[3], args[4]});
        }
    }
    logo_bind(amx, args);
    int job = square_context(amx, 0x140c) ? square_job(amx) : -1;
    /* A Plane takes its own reference. Keep the shared slot pinned until
     * this exact texture has been handed off after the stock animation. */
    int handed_off = job >= 0 && args[0] == 16 &&
        args[2] && args[2] == square_cache[square_jobs[job].slot].texture;
    int result = native(SET_TEXTURE, amx, args);
    if (handed_off)
        square_drop(job);
    return result;
}
