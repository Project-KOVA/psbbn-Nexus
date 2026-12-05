/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Kept apart from the catalog. The key is the registered Nexus APA title. */
#include "../../include/nexus_sonic_settings.h"
#include "../../include/nexus_ps1.h"
enum { SETTINGS_CORE_DEFAULT, SETTINGS_CORE_NEUTRINO, SETTINGS_CORE_OPL };
enum { CARD_DEFAULT, CARD_PHYSICAL, CARD_SHARED };
enum { SETTINGS_LOGO_DEFAULT, SETTINGS_LOGO_ON, SETTINGS_LOGO_OFF };
enum { SETTINGS_DISPLAY_COUNT = NX_SONIC_DISPLAY_COUNT,
       SETTINGS_COMPAT_MASK = NX_SONIC_COMPAT_MASK, SETTINGS_PATH_BYTES = 96 };
struct game_preferences { unsigned char core, display, compatibility, opl_display, opl_compatibility, card, disable_return, logo; };
static const char settings_default_path[] = "/opt0/bn/nexus/game-settings/default";
static const char settings_card_path[] = "/opt0/bn/nexus/game-settings/card-default";
static const char settings_logo_path[] = "/opt0/bn/nexus/game-settings/logo-default";
static const char settings_ps1_default_path[] = "/opt0/bn/nexus/library/ps1/" NX_PS1_CARD_DEFAULT_NAME;

static int settings_managed_record(const int *uri, int platform)
{
    const char prefix[]="pfs:/PP.NEXUS.";
    unsigned i;
    for(i=0;i<sizeof(prefix)-1;i++)if(uri[i]!=prefix[i])return 0;
    if(uri[i++]!=platform)return 0;
    for(;i<sizeof(prefix)+16;i++) {
        int c=uri[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return 0;
    }
    return !uri[i];
}
static int settings_library_record(const int *uri)
{
    return settings_managed_record(uri,'L') || (NEXUS_PS1_PREVIEW && settings_managed_record(uri,'P'));
}

static int settings_ps1_card_path(const int *uri, char path[SETTINGS_PATH_BYTES])
{
    static const char root[] = "/opt0/bn/nexus/library/ps1/card-";
    enum { TITLE_PREFIX = sizeof("pfs:/PP.NEXUS.P") - 1 };
    if (!NEXUS_PS1_PREVIEW || !settings_managed_record(uri, 'P')) return 0;
    for (unsigned i = 0; i < sizeof(root)-1; ++i) path[i] = root[i];
    for (unsigned i = 0; i <= 16; ++i) path[sizeof(root)-1+i] = uri[TITLE_PREFIX+i];
    return 1;
}

static int settings_path(const int *uri, char path[SETTINGS_PATH_BYTES])
{
    if(NEXUS_PS1_PREVIEW && settings_managed_record(uri,'P'))return 0;
    const char prefix[] = "pfs:/PP.NEXUS.";
    const char root[] = "/opt0/bn/nexus/game-settings/";
    unsigned size = 0;
    for (unsigned i = 0; i < sizeof(prefix)-1; ++i)
        if (uri[i] != prefix[i]) return 0;
    for (unsigned i = 0; i < sizeof(root)-1; ++i) path[size++] = root[i];
    unsigned start = size;
    for (unsigned i = 5; uri[i]; ++i) {
        int c = uri[i];
        if (i-5 == 32 || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'f') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
            return 0;
        path[size++] = c;
    }
    if (size == start + sizeof(prefix)-1-5) return 0;
    path[size] = 0;
    return 1;
}

/* Returns bytes read, zero for a missing record and -1 on I/O failure. */
static int read_title_state(const char *path, unsigned char *record, unsigned capacity)
{
    int fd = collection_settings_syscall(4005, (uintptr_t)path, 0, 0);
    if (fd < 0) return fd == -2 ? 0 : -1;
    unsigned used = 0;
    int result = 0;
    while (used < capacity) {
        int count = collection_settings_syscall(4003, fd, (uintptr_t)(record+used), capacity-used);
        if (count == -4) continue;
        if (count <= 0) { result = count; break; }
        used += count;
    }
    if (collection_settings_syscall(4006, fd, 0, 0) < 0 || result < 0 || !used) return -1;
    return used;
}

static int settings_load(const char *path, struct game_preferences *value)
{
    unsigned char record[14] = {0};
    *value = (struct game_preferences){0};
    int used = read_title_state(path, record, sizeof(record));
    if (!used) return 1;
    if (used != 8 && (!NEXUS_OPL_PREVIEW || used < 10 || used > 13)) return 0;
    if (record[0] != 'N' || record[1] != 'X' || record[2] != 'G' || record[3] != 'S' ||
        record[4] != (used == 8 ? 1 : used - 8) || record[5] > (used == 8 ? SETTINGS_CORE_NEUTRINO : SETTINGS_CORE_OPL) ||
        record[6] >= SETTINGS_DISPLAY_COUNT ||
        (record[7] & ~SETTINGS_COMPAT_MASK)) return 0;
    if (used >= 10 && (record[8] >= NX_OPL_DISPLAY_COUNT || (record[9] & ~NX_OPL_COMPAT_MASK))) return 0;
    if (used >= 11 && record[10] > CARD_SHARED) return 0;
    if (used >= 12 && record[11] > 1) return 0;
    if (used == 13 && record[12] > SETTINGS_LOGO_OFF) return 0;
    *value = (struct game_preferences){record[5], record[6], record[7],
                                      used >= 10 ? record[8] : 0, used >= 10 ? record[9] : 0,
                                      used >= 11 ? record[10] : CARD_DEFAULT,
                                      used >= 12 ? record[11] : 0,
                                      used == 13 ? record[12] : SETTINGS_LOGO_DEFAULT};
    return 1;
}

static int settings_ps1_card_load(const char *path)
{
    unsigned char record[6];
    int size = read_title_state(path, record, sizeof(record));
    if (!size) return NX_PS1_CARD_GAME;
    if (size != 5 || record[0] != 'N' || record[1] != 'X' ||
        record[2] != 'P' || record[3] != 'V' || record[4] > NX_PS1_CARD_MODE_MAX)
        return -1;
    return record[4];
}

static void settings_ps1_choice_path(const char *card, char path[SETTINGS_PATH_BYTES])
{
    const char prefix[] = "/opt0/bn/nexus/library/ps1/" NX_PS1_CARD_CHOICE_PREFIX;
    unsigned i;
    for (i = 0; i < sizeof(prefix)-1; ++i) path[i] = prefix[i];
    card += sizeof("/opt0/bn/nexus/library/ps1/card-")-1;
    while ((path[i++] = *card++)) {}
}

static int settings_ps1_read_choice(const char *path)
{
    unsigned char record[6];
    int size = read_title_state(path, record, sizeof(record));
    if (!size) return NX_PS1_CHOICE_MISSING;
    if (size != 5 || record[0] != 'N' || record[1] != 'X' || record[2] != 'P' ||
        record[3] != 'C' || record[4] > NX_PS1_USE_PHYSICAL) return -1;
    return record[4];
}

static int settings_ps1_title_choice(const char *card_path, int binding)
{
    char path[SETTINGS_PATH_BYTES];
    settings_ps1_choice_path(card_path, path);
    int choice = settings_ps1_read_choice(path);
    if (choice != NX_PS1_CHOICE_MISSING) return choice;
    if (binding < 0) return -1;
    if (binding & NX_PS1_CARD_PHYSICAL_WRITE) return NX_PS1_USE_PHYSICAL;
    if (binding & NX_PS1_CARD_PHYSICAL_READ) return NX_PS1_USE_VIRTUAL;
    return NX_PS1_USE_DEFAULT;
}

static int settings_ps1_physical_available(void)
{
    unsigned char receipt[71];
    if (!NEXUS_PS1_PREVIEW ||
        read_title_state("/opt0/bn/nexus/library/ps1/capabilities", receipt, sizeof(receipt)) != 70 ||
        receipt[0] != 'N' || receipt[1] != 'X' || receipt[2] != 'P' || receipt[3] != '6' ||
        receipt[4] != '\n' || receipt[69] != '\n') return 0;
    for (unsigned i = 5; i < 69; ++i) {
        unsigned char c = receipt[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
    }
    return 1;
}

static int settings_ps1_default_card(void)
{
    if (settings_ps1_read_choice(settings_ps1_default_path) == NX_PS1_USE_PHYSICAL &&
        settings_ps1_physical_available()) return NX_PS1_USE_PHYSICAL;
    return NX_PS1_USE_VIRTUAL;
}

static int settings_default_card(void)
{
    unsigned char record[6];
    if (NEXUS_OPL_PREVIEW && read_title_state(settings_card_path, record, sizeof(record)) == 5 &&
        record[0] == 'N' && record[1] == 'X' && record[2] == 'C' && record[3] == '1' &&
        record[4] == CARD_SHARED) return CARD_SHARED;
    return CARD_PHYSICAL;
}

static int settings_default_core(void)
{
    if (!NEXUS_OPL_PREVIEW) return SETTINGS_CORE_NEUTRINO;
    unsigned char record[6];
    if (read_title_state(settings_default_path, record, sizeof(record)) == 5 &&
        record[0] == 'N' && record[1] == 'X' && record[2] == 'D' && record[3] == '1' &&
        (record[4] == SETTINGS_CORE_NEUTRINO || record[4] == SETTINGS_CORE_OPL)) return record[4];
    return SETTINGS_CORE_OPL;
}

static int settings_default_logo(void)
{
    unsigned char record[6] = {0};
    if (read_title_state(settings_logo_path, record, sizeof(record)) == 5 &&
        record[0] == 'N' && record[1] == 'X' && record[2] == 'L' && record[3] == '1' &&
        record[4] == SETTINGS_LOGO_OFF) return SETTINGS_LOGO_OFF;
    return SETTINGS_LOGO_ON;
}

static unsigned settings_launch_preferences(struct game_preferences value)
{
    int logo = value.logo ? value.logo : settings_default_logo();
    return (value.disable_return ? NX_RETURN_DISABLE : 0) | (logo == SETTINGS_LOGO_OFF ? NX_LOGO_DISABLE : 0);
}

static int settings_effective_core(int saved, int default_core, int opl_available)
{
    int core = saved == SETTINGS_CORE_DEFAULT ? default_core : saved;
    return core == SETTINGS_CORE_OPL && opl_available ? SETTINGS_CORE_OPL : SETTINGS_CORE_NEUTRINO;
}

static int save_title_state(const char *path, const void *data, unsigned size)
{
    const unsigned char *record = data;
    char temp[SETTINGS_PATH_BYTES];
    unsigned n = 0;
    while (path[n]) { temp[n] = path[n]; ++n; }
    temp[n++] = '.';
    unsigned pid = collection_settings_syscall(4020, 0, 0, 0);
    for (unsigned digit = 0; digit < 8; ++digit) temp[n++] = 'a' + ((pid >> (digit*4)) & 15);
    temp[n] = 0;
    collection_settings_syscall(4010, (uintptr_t)temp, 0, 0);
    /* O_WRONLY|O_CREAT|O_EXCL in the Linux MIPS ABI. */
    int fd = collection_settings_syscall(4005, (uintptr_t)temp, 0x501, 0600);
    if (fd < 0) return 0;
    unsigned written = 0;
    while (written < size) {
        int count = collection_settings_syscall(4004, fd, (uintptr_t)(record+written), size-written);
        if (count == -4) continue;
        if (count <= 0) break;
        written += count;
    }
    int synced = written == size && collection_settings_syscall(4118, fd, 0, 0) == 0;
    int closed = collection_settings_syscall(4006, fd, 0, 0) == 0;
    if (synced && closed && collection_settings_syscall(4038, (uintptr_t)temp, (uintptr_t)path, 0) == 0)
        return 1;
    collection_settings_syscall(4010, (uintptr_t)temp, 0, 0);
    return 0;
}

static int settings_save(const char *path, struct game_preferences value)
{
    unsigned char record[] = {'N', 'X', 'G', 'S', NEXUS_OPL_PREVIEW ? 5 : 1, value.core, value.display,
                              value.compatibility, value.opl_display, value.opl_compatibility, value.card, value.disable_return, value.logo};
    return save_title_state(path, record, NEXUS_OPL_PREVIEW ? sizeof(record) : 8);
}

static int settings_save_ps1_choice(const char *path, unsigned char mode)
{
    const unsigned char record[] = {'N', 'X', 'P', 'C', mode};
    return save_title_state(path, record, sizeof(record));
}

enum { SETTINGS_SAVE_FAILED = -1, SETTINGS_SAVE_PENDING, SETTINGS_SAVE_DONE };
static struct {
    int pid, result;
    char path[SETTINGS_PATH_BYTES];
    struct game_preferences previous, value;
    int default_core, default_card;
} settings_write;

static int settings_same_save(const char *path)
{
    const char *saved = settings_write.path;
    while (*path && *path == *saved) { ++path; ++saved; }
    return *path == *saved;
}

static void settings_save_poll(void)
{
    if (!settings_write.pid) return;
    int status = 0;
    /* Linux o32 waitpid(pid, &status, WNOHANG). Retry an interruption next poll. */
    int pid = collection_settings_syscall(4007, settings_write.pid, (uintptr_t)&status, 1);
    if (pid == 0 || pid == -4) return;
    settings_write.result = pid == settings_write.pid && status == 0 ? SETTINGS_SAVE_DONE : SETTINGS_SAVE_FAILED;
    settings_write.pid = 0;
}

static int settings_save_pending(const char *path)
{
    return settings_write.pid && settings_same_save(path);
}

static int settings_start_save(const char *path, struct game_preferences value,
                               struct game_preferences previous, int default_core, int default_card)
{
    if (settings_write.pid) return SETTINGS_SAVE_FAILED;
#if defined(__mips__) || defined(TEST_ASYNC_GAME_SETTINGS)
    /* The child touches only the preference file and exits via the kernel.
     * Dashboard script, scene and libc state belong to the parent process. */
    int pid = collection_settings_syscall(4002, 0, 0, 0);
    if (pid < 0) return SETTINGS_SAVE_FAILED;
    if (pid == 0) {
        collection_settings_syscall(4001, settings_save(path, value) ? 0 : 1, 0, 0);
        __builtin_trap();
    }
    for (unsigned i = 0; (settings_write.path[i] = path[i]); ++i) {}
    settings_write.value = value;
    settings_write.previous = previous;
    settings_write.default_core = default_core;
    settings_write.default_card = default_card;
    settings_write.result = SETTINGS_SAVE_PENDING;
    settings_write.pid = pid;
    return SETTINGS_SAVE_PENDING;
#else
    (void)previous; (void)default_core; (void)default_card;
    return settings_save(path, value) ? SETTINGS_SAVE_DONE : SETTINGS_SAVE_FAILED;
#endif
}

static int settings_save_default_card(int card)
{
    unsigned char record[] = {'N', 'X', 'C', '1', card};
    return save_title_state(settings_card_path, record, sizeof(record));
}

static int settings_save_default_core(int core)
{
    unsigned char record[] = {'N', 'X', 'D', '1', core};
    return save_title_state(settings_default_path, record, sizeof(record));
}

static int settings_save_default_logo(int logo)
{
    unsigned char record[] = {'N', 'X', 'L', '1', logo};
    return save_title_state(settings_logo_path, record, sizeof(record));
}
