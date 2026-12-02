/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#define _LARGEFILE64_SOURCE
#include "nexus_apps.h"
#include "nexus_mmce_internal.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#define APP_LIMIT 64
#define TABLE_MARKER "<!-- NEXUS APPS -->"
#define STATE "/opt0/bn/nexus/apps/"
#define SCRIPT "/opt0/bn/script/"
#define ARGS "menu_id=NEXUS-CHANNEL-APPS;channel_id=NEXUS-APPS"

struct app {
    struct nx_app_config cfg;
    char path[NX_APP_PATH_BYTES];
    uint32_t id;
    unsigned checked;
};

struct apps {
    struct app entries[APP_LIMIT];
    size_t used;
};

struct hdd {
    struct nx_exfat exfat;
    struct apps *apps;
    int descriptor;
};

static int elf_header(const unsigned char *header, uint64_t bytes)
{
    return bytes >= 52 && !memcmp(header, "\177ELF\1\1\1", 7) &&
        header[16] == 2 && header[17] == 0 && header[18] == 8 && header[19] == 0;
}

static struct app *add(struct apps *apps, const struct nx_app_config *cfg,
                       const char *prefix, const char *folder, size_t length)
{
    struct app *app;
    int count;
    if (apps->used == APP_LIMIT || !length || length >= NX_APP_PATH_BYTES)
        return NULL;
    app = &apps->entries[apps->used];
    count = snprintf(app->path, sizeof(app->path), "%s%.*s/%s",
                     prefix, (int)length, folder, cfg->boot);
    if (count < 0 || (size_t)count >= sizeof(app->path) || !nx_app_native_path(app->path))
        return NULL;
    app->cfg = *cfg;
    app->id = nx_app_key(app->path);
    app->checked = 0;
    ++apps->used;
    return app;
}

static int visit_config(void *context, const char *path, const struct nx_exfat_file *file)
{
    struct hdd *hdd = context;
    struct nx_app_config config;
    char data[NX_APP_CONFIG_BYTES];
    const char *folder = strchr(path, '/');
    const char *leaf = folder ? strchr(++folder, '/') : NULL;
    if (leaf && !strcmp(leaf + 1, "title.cfg") && file->length <= sizeof(data) &&
        !nx_exfat_read(&hdd->exfat, file, 0, data, (size_t)file->length) &&
        nx_app_config(data, (size_t)file->length, &config))
        add(hdd->apps, &config, "ata0:/APPS/", folder, leaf - folder);
    return 0;
}

static int visit_elf(void *context, const char *path, const struct nx_exfat_file *file)
{
    struct hdd *hdd = context;
    const char *folder = strchr(path, '/');
    unsigned char header[52];
    size_t i;
    if (!folder)
        return 0;
    for (i = 0; i < hdd->apps->used; ++i) {
        struct app *app = &hdd->apps->entries[i];
        if (app->path[0] == 'a' && !strcmp(app->path + 11, folder + 1) &&
            file->length >= sizeof(header) &&
            !nx_exfat_read(&hdd->exfat, file, 0, header, sizeof(header)))
            app->checked = elf_header(header, file->length);
    }
    return 0;
}

static int read_disk(void *context, uint64_t offset, void *data, size_t size)
{
    const struct hdd *hdd = context;
    size_t used = 0;
    while (used < size) {
        ssize_t n = pread64(hdd->descriptor, (char *)data + used, size - used, (off64_t)(offset + used));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return -1;
        used += n;
    }
    return 0;
}

static void scan_hdd(struct apps *apps, const char *device)
{
    struct hdd disk;
    struct nx_reader reader;
    struct nx_hybrid_layout layout;
    unsigned long long bytes = 0;
    size_t start = apps->used;
    int status;
    disk.apps = apps;
    disk.descriptor = open(device, O_RDONLY | O_NOFOLLOW);
    if (disk.descriptor < 0)
        return;
#ifdef NX_APPS_HOST_TEST
    {
        struct stat64 stat;
        status = fstat64(disk.descriptor, &stat);
        bytes = status ? 0 : stat.st_size;
    }
#else
    {
        struct stat st;
        status = fstat(disk.descriptor, &st) || !S_ISBLK(st.st_mode) ||
            st.st_rdev != NX_MMCE_INTERNAL_RDEV || nx_linux_block_capacity(disk.descriptor, &bytes);
    }
#endif
    reader.context = &disk;
    reader.size = bytes;
    reader.read_at = read_disk;
    if (!status && !nx_hybrid_layout(&reader, &layout) &&
        !nx_exfat_open(&disk.exfat, &reader, layout.exfat_offset, layout.exfat_length)) {
        status = nx_exfat_walk_under(&disk.exfat, "APPS", visit_config, &disk);
        if (!status)
            status = nx_exfat_walk_under(&disk.exfat, "APPS", visit_elf, &disk);
        if (status)
            apps->used = start;
    }
    close(disk.descriptor);
}

static void scan_card(struct apps *apps, const char *root, int port)
{
    DIR *dir;
    struct dirent *entry;
    char prefix[] = "mc0:/";
    static const char suffix[] = "/title.cfg";
    prefix[2] += port;
    dir = opendir(root);
    if (!dir)
        return;
    while ((entry = readdir(dir)) && apps->used < APP_LIMIT) {
        struct nx_app_config config;
        struct app *app;
        struct stat info;
        unsigned char header[52];
        char path[512], data[NX_APP_CONFIG_BYTES + 1];
        FILE *file;
        size_t n;
        int count;
        if (!strchr(entry->d_name, '_'))
            continue;
        count = snprintf(path, sizeof(path), "%s/%s%s", root, entry->d_name, suffix);
        if (count < 0 || (size_t)count >= sizeof(path) || lstat(path, &info) || !S_ISREG(info.st_mode))
            continue;
        file = fopen(path, "rb");
        if (!file)
            continue;
        n = fread(data, 1, sizeof(data), file);
        if (ferror(file))
            n = 0;
        fclose(file);
        if (!nx_app_config(data, n, &config))
            continue;
        app = add(apps, &config, prefix, entry->d_name, strlen(entry->d_name));
        if (!app)
            continue;
        count = snprintf(path, sizeof(path), "%s/%s", root, app->path + 5);
        if (count < 0 || (size_t)count >= sizeof(path) || lstat(path, &info) || !S_ISREG(info.st_mode))
            continue;
        file = fopen(path, "rb");
        if (file) {
            if (fread(header, 1, sizeof(header), file) == sizeof(header))
                app->checked = elf_header(header, info.st_size);
            fclose(file);
        }
    }
    closedir(dir);
}

#ifndef NX_APPS_HOST_TEST
static void mount_card(struct apps *apps, int port)
{
    char device[] = "/dev/ps2mc00", root[] = "/var/tmp/nexus-apps-mc0";
    struct stat info;
    size_t first = apps->used;
    device[10] += port;
    root[sizeof(root) - 2] += port;
    if ((mkdir(root, 0700) && errno != EEXIST) ||
        lstat(root, &info) || !S_ISDIR(info.st_mode) || info.st_uid != 0)
        return;
    if (mount(device, root, "ps2mcfs", MS_RDONLY, NULL)) {
        if (errno != ENODEV && errno != ENOSYS)
            return;
        if (system("/sbin/modprobe ps2mcfs >/dev/null 2>&1") ||
            mount(device, root, "ps2mcfs", MS_RDONLY, NULL))
            return;
    }
    scan_card(apps, root, port);
    if (umount(root))
        apps->used = first;
    else
        rmdir(root);
}
#endif

static int xml_title(FILE *out, const char *title)
{
    while (*title) {
        const char *entity = NULL;
        switch (*title) {
        case '&': entity = "&amp;"; break;
        case '<': entity = "&lt;"; break;
        case '>': entity = "&gt;"; break;
        case '"': entity = "&quot;"; break;
        }
        if (entity ? fputs(entity, out) == EOF : fputc((unsigned char)*title, out) == EOF)
            return 0;
        ++title;
    }
    return 1;
}

static int by_title(const void *a, const void *b)
{
    const struct app *left = a, *right = b;
    int result = strcmp(left->cfg.title, right->cfg.title);
    return result ? result : strcmp(left->path, right->path);
}

static int unique(const struct apps *apps, size_t index)
{
    size_t i;
    const struct app *app = &apps->entries[index];
    if (!app->checked)
        return 0;
    for (i = 0; i < apps->used; ++i)
        if (i != index && apps->entries[i].checked && apps->entries[i].id == app->id)
            return 0;
    return 1;
}

static int rows(FILE *out, const struct apps *apps)
{
    size_t i, count = 0;
    for (i = 0; i < apps->used; ++i) {
        const struct app *app = &apps->entries[i];
        const char *source = app->path[0] == 'a' ? "HDD" : app->path[2] == '0' ? "MC 1" : "MC 2";
        if (!unique(apps, i))
            continue;
        if (fprintf(out, "    <ITEM id=\"NEXUS-APP-%08x\" label=\"", app->id) < 0 ||
            !xml_title(out, app->cfg.title) ||
            fprintf(out, " [%s]\" link=\"href\" linkargs=\"" ARGS
                         "\" href=\"file:" SCRIPT "nexus-app-run-%08x.xml\" />\n", source, app->id) < 0)
            return 0;
        ++count;
    }
    return count || fputs("    <ITEM id=\"NEXUS-APP-EMPTY\" label=\"No apps found\" link=\"disable\" />\n", out) != EOF;
}

static int publish(const struct apps *apps, const char *template, const char *output)
{
    char line[2048], temporary[512];
    FILE *source, *out;
    int count = snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", output);
    int descriptor, seen = 0, okay = 1;
    if (count < 0 || (size_t)count >= sizeof(temporary) || !(source = fopen(template, "rb")))
        return 0;
    descriptor = mkstemp(temporary);
    out = descriptor < 0 ? NULL : fdopen(descriptor, "wb");
    if (!out) {
        if (descriptor >= 0) {
            close(descriptor);
            unlink(temporary);
        }
        fclose(source);
        return 0;
    }
    while (okay && fgets(line, sizeof(line), source)) {
        if (strstr(line, TABLE_MARKER))
            okay = ++seen == 1 && rows(out, apps);
        else
            okay = fputs(line, out) != EOF;
    }
    okay = okay && seen == 1 && !ferror(source);
    fclose(source);
    if (fclose(out))
        okay = 0;
    if (!okay || rename(temporary, output)) {
        unlink(temporary);
        return 0;
    }
    return 1;
}

static int launch(const struct apps *apps, const char *key)
{
    char *end;
    unsigned long id;
    size_t i;
    FILE *out;
    if (strlen(key) != 8 || strspn(key, "0123456789abcdef") != 8)
        return 0;
    id = strtoul(key, &end, 16);
    if (*end)
        return 0;
    for (i = 0; i < apps->used; ++i) {
        if (apps->entries[i].id != id || !unique(apps, i))
            continue;
        out = fopen(STATE "launch", "wb");
        if (!out)
            return 0;
        if (fprintf(out, NX_APP_TOKEN_PREFIX "%s", apps->entries[i].path) < 0 || fputc(0, out) == EOF) {
            fclose(out);
            unlink(STATE "launch");
            return 0;
        }
        return !fclose(out);
    }
    return 0;
}

int main(int argc, char **argv)
{
    static struct apps apps;
    const char *device = NX_MMCE_INTERNAL_PATH, *template = SCRIPT "nexus-apps-template.xml";
    const char *output = SCRIPT "nexus-apps-live.xml";
    int lock = -1, result;
#ifdef NX_APPS_HOST_TEST
    if (argc != 6)
        return 2;
    device = argv[1];
    template = argv[4];
    output = argv[5];
#else
    if ((argc != 2 || strcmp(argv[1], "refresh")) && (argc != 3 || strcmp(argv[1], "launch")))
        return 2;
    lock = open(STATE "lock", O_RDWR | O_CREAT | O_NOFOLLOW, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
        if (lock >= 0)
            close(lock);
        return 1;
    }
    if (argc == 3) {
        unlink(STATE "launch");
        close(lock);
        return 1;
    }
#endif
    scan_hdd(&apps, device);
#ifdef NX_APPS_HOST_TEST
    scan_card(&apps, argv[2], 0);
    scan_card(&apps, argv[3], 1);
#else
    mount_card(&apps, 0);
    mount_card(&apps, 1);
#endif
    qsort(apps.entries, apps.used, sizeof(apps.entries[0]), by_title);
    result = argc == 3 ? launch(&apps, argv[2]) : publish(&apps, template, output);
    if (lock >= 0)
        close(lock);
    return result ? 0 : 1;
}
