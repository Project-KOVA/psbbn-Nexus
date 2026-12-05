/* SPDX-License-Identifier: MIT */
/* Host readback through the same hybrid-layout, ELF and exFAT checks as Nexus. */
#define _FILE_OFFSET_BITS 64
#include "nexus_apps.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

struct selection {
    const char *path;
    struct nx_exfat_file file;
};

struct app_reader {
    struct nx_exfat *volume;
    struct nx_exfat_file file;
};

static int disk_read(void *context, uint64_t offset, void *buffer, size_t size)
{
    FILE *disk = context;
    return fseeko(disk, offset, SEEK_SET) || fread(buffer, 1, size, disk) != size;
}

static int select_file(void *context, const char *path, const struct nx_exfat_file *file)
{
    struct selection *selection = context;
    if (file->directory || strcmp(path, selection->path))
        return NX_EX_OK;
    if (!file->length || file->valid_length != file->length)
        return NX_EX_BAD;
    selection->file = *file;
    return NX_EX_END;
}

static int app_read(void *context, uint32_t offset, void *buffer, size_t size)
{
    struct app_reader *app = context;
    return nx_exfat_read(app->volume, &app->file, offset, buffer, size);
}

static int verify_app(struct nx_exfat *volume)
{
    const char *path = "ata0:/APPS/SMS/SMS.ELF";
    struct selection cfg = {.path = "APPS/SMS/title.cfg"};
    struct selection elf = {.path = "APPS/SMS/SMS.ELF"};
    struct nx_app_config app;
    struct app_reader reader = {.volume = volume};
    char data[NX_APP_CONFIG_BYTES];
    if (nx_exfat_walk_under(volume, "APPS", select_file, &cfg) != NX_EX_END ||
        cfg.file.length > sizeof(data) || nx_exfat_read(volume, &cfg.file, 0, data, cfg.file.length) ||
        !nx_app_config(data, cfg.file.length, &app) || strcmp(app.boot, "SMS.ELF") ||
        !nx_app_native_path(path) || nx_app_key(path) != 0xc617b56d ||
        nx_exfat_walk_under(volume, "APPS", select_file, &elf) != NX_EX_END ||
        elf.file.length > UINT32_MAX)
        return 0;
    reader.file = elf.file;
    return nx_app_elf(app_read, &reader, elf.file.length);
}

int main(int argc, char **argv)
{
    struct stat info;
    struct nx_hybrid_layout layout;
    struct nx_exfat volume;
    struct nx_exfat_cursor cursor;
    struct selection video = {0};
    struct nx_reader disk = {.read_at = disk_read};
    unsigned char buffer[32768];
    FILE *input, *output;
    uint64_t offset = 0;
    if (argc != 4 || !(input = fopen(argv[1], "rb")) || fstat(fileno(input), &info) ||
        !S_ISREG(info.st_mode))
        return 1;
    disk.context = input;
    disk.size = info.st_size;
    video.path = argv[2];
    if (nx_hybrid_layout(&disk, &layout) ||
        nx_exfat_open(&volume, &disk, layout.exfat_offset, layout.exfat_length) ||
        !verify_app(&volume) ||
        nx_exfat_walk_under(&volume, "Movies", select_file, &video) != NX_EX_END ||
        !(output = fopen(argv[3], "wb")))
        return 1;
    nx_exfat_cursor_init(&cursor, &video.file);
    while (offset < video.file.length) {
        size_t size = sizeof(buffer);
        if (video.file.length - offset < size)
            size = video.file.length - offset;
        if (nx_exfat_cursor_read(&volume, &cursor, offset, buffer, size) ||
            fwrite(buffer, 1, size, output) != size)
            return 1;
        offset += size;
    }
    return fclose(output) || fclose(input);
}
