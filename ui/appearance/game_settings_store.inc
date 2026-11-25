/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Kept apart from the catalog. The key is the registered Nexus APA title. */
enum { SETTINGS_CORE_DEFAULT, SETTINGS_CORE_NEUTRINO, SETTINGS_CORE_OPL };
enum { SETTINGS_DISPLAY_COUNT = 6, SETTINGS_COMPAT_MASK = 0x2d, SETTINGS_PATH_BYTES = 96 };
struct game_preferences { unsigned char core, display, compatibility; };

static int settings_path(const int *uri, char path[SETTINGS_PATH_BYTES])
{
    const char prefix[] = "pfs:/PP.NEXUS.";
    const char root[] = "/opt0/bn/nexus/game-settings/";
    unsigned size = 0;
    for (unsigned i = 0; i < sizeof(prefix)-1; ++i)
        if (uri[i] != prefix[i]) return 0;
    for (unsigned i = 0; i < sizeof(root)-1; ++i) path[size++] = root[i];
    unsigned start = size;
    for (unsigned i = 5; uri[i]; ++i) {
        int c = uri[i];
        if (i-5 == 32 || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
            return 0;
        path[size++] = c;
    }
    if (size == start + sizeof(prefix)-1-5) return 0;
    path[size] = 0;
    return 1;
}

static int settings_load(const char *path, struct game_preferences *value)
{
    unsigned char record[9];
    *value = (struct game_preferences){0, 0, 0};
    int fd = collection_settings_syscall(4005, (uintptr_t)path, 0, 0);
    if (fd < 0) return fd == -2;
    unsigned used = 0;
    while (used < sizeof(record)) {
        int count = collection_settings_syscall(4003, fd, (uintptr_t)(record+used), sizeof(record)-used);
        if (count == -4) continue;
        if (count <= 0) { if (count < 0) used = 0; break; }
        used += count;
    }
    collection_settings_syscall(4006, fd, 0, 0);
    if (used != 8 || record[0] != 'N' || record[1] != 'X' || record[2] != 'G' || record[3] != 'S' ||
        record[4] != 1 || record[5] >= SETTINGS_CORE_OPL || record[6] >= SETTINGS_DISPLAY_COUNT ||
        (record[7] & ~SETTINGS_COMPAT_MASK)) return 0;
    *value = (struct game_preferences){record[5], record[6], record[7]};
    return 1;
}

static int settings_save(const char *path, struct game_preferences value)
{
    unsigned char record[] = {'N', 'X', 'G', 'S', 1, value.core, value.display, value.compatibility};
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
    while (written < sizeof(record)) {
        int count = collection_settings_syscall(4004, fd, (uintptr_t)(record+written), sizeof(record)-written);
        if (count == -4) continue;
        if (count <= 0) break;
        written += count;
    }
    int synced = written == sizeof(record) && collection_settings_syscall(4118, fd, 0, 0) == 0;
    int closed = collection_settings_syscall(4006, fd, 0, 0) == 0;
    if (synced && closed && collection_settings_syscall(4038, (uintptr_t)temp, (uintptr_t)path, 0) == 0)
        return 1;
    collection_settings_syscall(4010, (uintptr_t)temp, 0, 0);
    return 0;
}
