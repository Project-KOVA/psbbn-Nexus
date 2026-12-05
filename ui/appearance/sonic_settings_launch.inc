/* Extend the original signed HDD-application launch for registered Nexus titles.
 * Callback names retain the existing native hook ABI. */
enum { SONIC_BOOT_PATH = 0x4ce888, SONIC_SET_SLOT = 0x4d0ee0,
       SONIC_COMMIT = 0x4d1048, SONIC_BOOT_DES = 0x4949a8 };

static struct {
    void *script;
    char token[NX_SONIC_SETTINGS_BYTES];
} sonic_launch;

#include "library_launch.inc"

static void sonic_encode_slot(const unsigned char encrypted[8], int slot[13])
{
    /* Stock AMX reads the per-word-swapped DES result in packed-cell order.
     * This is the stock base64 alphabet with its final ROT13 already applied. */
    static const char alphabet[] = "NOPQRSTUVWXYZABCDEFGHIJKLMnopqrstuvwxyzabcdefghijklm0123456789+/";
    unsigned bits = 0, kept = 0, used = 0;
    for (unsigned i = 0; i < 8; ++i) {
        bits = (bits << 8) | encrypted[i ^ 3];
        kept += 8;
        while (kept >= 6) {
            kept -= 6;
            slot[used++] = alphabet[(bits >> kept) & 63];
        }
    }
    slot[used++] = alphabet[(bits << (6 - kept)) & 63];
    slot[used++] = '=';
    slot[used] = 0;
}

int collection_sonic_path(void *amx, const int *args)
{
    int handled;
    settings_save_poll();
    library_launch.armed=0;
    int prepared=library_launch_path(amx,args,&handled);
    if(handled){sonic_launch.script=0;return prepared;}
    if (view.library_page && amx == view.script && args[0] == 12 &&
        next_instruction(amx) == 0x1426c && vmc_creation_pending()) return -7;
    int type = native(SONIC_BOOT_PATH, amx, args);
    if (!view.library_page || amx != view.script || args[0] != 12 || next_instruction(amx) != 0x1426c)
        return type;
    sonic_launch.script = 0;
    unsigned offset = args[2], stack = ((const unsigned *)amx)[AMX_STACK];
    unsigned top = ((const unsigned *)amx)[AMX_STACK_TOP];
    if (type != 2 || (offset & 3) || offset < stack || offset >= top || top-offset < 4)
        return type;
    int *boot_cells = address(amx, offset);
    if (!boot_cells) return type;
    char boot_path[64];
    unsigned n, capacity = top-offset;
    int packed = (unsigned)boot_cells[0] > 255;
    if (!packed) capacity /= 4;
    for (n = 0; n < sizeof(boot_path) && n < capacity; ++n) {
        unsigned c = packed ? ((unsigned)boot_cells[n/4] >> ((3-n%4)*8)) & 255 : (unsigned)boot_cells[n];
        if (c > 127) return type;
        boot_path[n] = (char)c;
        if (!c) break;
    }
    if (n == sizeof(boot_path) || n == capacity || n < sizeof("hdd0:PP.NEXUS.X:PATINFO")-1)
        return type;
    const char prefix[] = "hdd0:PP.NEXUS.", suffix[] = ":PATINFO";
    for (unsigned i = 0; i < sizeof(prefix)-1; ++i)
        if (boot_path[i] != prefix[i]) return type;
    for (unsigned i = 0; i < sizeof(suffix); ++i)
        if (boot_path[n-8+i] != suffix[i]) return type;
    unsigned partition_bytes = n-5-8;
    if (partition_bytes > 32) return type;
    boot_path[n-8] = 0;
    int uri[sizeof("pfs:/")+32];
    literal(uri, "pfs:/");
    for (unsigned i = 0; i <= partition_bytes; ++i) uri[5+i] = (unsigned char)boot_path[5+i];
    char path[SETTINGS_PATH_BYTES];
    struct game_preferences value;
    if (!settings_path(uri, path)) return type;
    if (settings_save_pending(path)) return -7;
    if (!settings_load(path, &value)) return type;
    int core = settings_effective_core(value.core, settings_default_core(), NEXUS_OPL_PREVIEW);
    int card = value.card == CARD_DEFAULT ? settings_default_card() : value.card;
    int selected = core == SETTINGS_CORE_OPL ?
        nx_sonic_encode(card == CARD_SHARED ? '4' : '2', value.opl_display, value.opl_compatibility | settings_launch_preferences(value), sonic_launch.token) :
        (card == CARD_SHARED || value.display || value.compatibility || value.disable_return) &&
        nx_sonic_encode(card == CARD_SHARED ? '3' : '1', value.display, value.compatibility | settings_launch_preferences(value), sonic_launch.token);
    if (selected)
        sonic_launch.script = amx;
    return type;
}

int collection_sonic_commit(void *amx, const int *args)
{
    int handled;
    int result=library_commit(amx,args,&handled);
    if(handled)return result;
    if (amx != sonic_launch.script) return native(SONIC_COMMIT, amx, args);
    sonic_launch.script = 0;
    if (args[0] != 4 || args[1] != 3 || next_instruction(amx) != 0x1490c)
        return native(SONIC_COMMIT, amx, args);
    int offset, *scratch;
    if (!begin_scratch(amx, 13, &offset, &scratch)) return native(SONIC_COMMIT, amx, args);
    unsigned char encrypted[9];
    int size = guest_call(SONIC_BOOT_DES, sonic_launch.token, (uintptr_t)encrypted, 0, 0);
    if (size == 8) {
        sonic_encode_slot(encrypted, scratch);
        native(SONIC_SET_SLOT, amx, (int[]){8, 3, offset});
    }
    end_scratch(amx, offset);
    if (size != 8) return native(SONIC_COMMIT, amx, args);
    return native(SONIC_COMMIT, amx, (int[]){4, 4});
}
