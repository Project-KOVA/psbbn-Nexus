/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "nexus_ps1.h"
#include "nexus_vmc_create.h"
#include "psxcore_file.h"

static const char pending[] = "0:/POPS/CARDS/NX_SHARED.NEW";
static const char published[] = "0:" NX_PS1_SHARED_DIR;
static const char *const staged_cards[] = {
    "0:/POPS/CARDS/NX_SHARED.NEW/card0.vmc", "0:/POPS/CARDS/NX_SHARED.NEW/card1.vmc"
};
static const char *const published_cards[] = {
    "0:" NX_PS1_SHARED_DIR "/card0.vmc", "0:" NX_PS1_SHARED_DIR "/card1.vmc"
};

static int valid_card(const char *path)
{
    FIL file;
    unsigned char header[128], checksum = 0;
    UINT used, i;
    int valid;
    if (f_open(&file, path, FA_READ) != FR_OK) return 0;
    valid = f_size(&file) == NP_FILE_CARD_BYTES &&
        f_read(&file, header, sizeof(header), &used) == FR_OK && used == sizeof(header) &&
        header[0] == 'M' && header[1] == 'C';
    if (valid) {
        for (i = 0; i < 127; ++i) checksum ^= header[i];
        valid = checksum == header[127];
    }
    return f_close(&file) == FR_OK && valid;
}

static int blank_card(const char *path, unsigned char *data, unsigned char *readback)
{
    FIL file;
    unsigned int pass, offset, frame;
    for (pass = 0; pass < 2; ++pass) {
        int ok = 1;
        if (f_open(&file, path, pass ? FA_READ : FA_WRITE | FA_CREATE_NEW) != FR_OK)
            return 0;
        for (offset = 0; offset < NP_FILE_CARD_BYTES; offset += NX_VMC_CREATE_CHUNK) {
            UINT used;
            FRESULT result;
            for (frame = 0; frame < NX_VMC_CREATE_CHUNK; frame += 128)
                np_file_card_format_frame((offset + frame) / 128, data + frame);
            result = pass ? f_read(&file, readback, NX_VMC_CREATE_CHUNK, &used) :
                            f_write(&file, data, NX_VMC_CREATE_CHUNK, &used);
            if (result != FR_OK || used != NX_VMC_CREATE_CHUNK ||
                (pass && memcmp(data, readback, NX_VMC_CREATE_CHUNK))) {
                ok = 0;
                break;
            }
        }
        if (f_size(&file) != NP_FILE_CARD_BYTES) ok = 0;
        if (f_close(&file) != FR_OK || !ok) return 0;
    }
    return 1;
}

static int ensure_directory(const char *path)
{
    FILINFO info;
    FRESULT result = f_stat(path, &info);
    if (result == FR_OK) return (info.fattrib & AM_DIR) != 0;
    return result == FR_NO_FILE && f_mkdir(path) == FR_OK;
}

int nx_vmc_create_ps1_pair(const FATFS *volume, unsigned char workspace[2 * NX_VMC_CREATE_CHUNK])
{
    FILINFO info;
    FRESULT result;
    unsigned int slot;
    if (!volume || volume->fs_type != FS_EXFAT || !workspace ||
        !ensure_directory("0:/POPS") || !ensure_directory("0:/POPS/CARDS"))
        return NX_VMC_CREATE_IO;
    result = f_stat(published, &info);
    if (result == FR_OK)
        return (info.fattrib & AM_DIR) && valid_card(published_cards[0]) &&
               valid_card(published_cards[1]) ? NX_VMC_CREATE_EXISTS : NX_VMC_CREATE_PENDING;
    if (result != FR_NO_FILE) return NX_VMC_CREATE_IO;
    result = f_mkdir(pending);
    if (result == FR_EXIST) return NX_VMC_CREATE_PENDING;
    if (result != FR_OK) return NX_VMC_CREATE_IO;

    for (slot = 0; slot < 2; ++slot)
        if (!blank_card(staged_cards[slot], workspace, workspace + NX_VMC_CREATE_CHUNK))
            return NX_VMC_CREATE_PENDING;

    /* Publish both slots together. Keep staging on an uncertain write or rename. */
#ifdef NX_VMC_CONSOLE_TRANSACTION
    nx_vmc_begin_publish();
#endif
    return f_rename(pending, published) == FR_OK ? NX_VMC_CREATED : NX_VMC_CREATE_PENDING;
}

#ifdef NX_VMC_CONSOLE_TRANSACTION
int nx_vmc_provision_ps1_pair(const FATFS *volume, unsigned char workspace[2 * NX_VMC_CREATE_CHUNK])
{
    static const char *const staging[] = {
        "0:" NX_PS1_SHARED_DIR "/card0.new", "0:" NX_PS1_SHARED_DIR "/card1.new"
    };
    unsigned int slot, missing = 0;
    FILINFO info;

    if (!volume || volume->fs_type != FS_EXFAT || !workspace ||
        !ensure_directory("0:/POPS") || !ensure_directory("0:/POPS/CARDS") ||
        !ensure_directory(published)) return NX_VMC_CREATE_IO;

    for (slot = 0; slot < 2; ++slot) {
        FRESULT result = f_stat(published_cards[slot], &info);
        if (result == FR_NO_FILE) missing |= 1u << slot;
        else if (result != FR_OK || !valid_card(published_cards[slot])) return NX_VMC_CREATE_PENDING;
    }
    if (!missing) return NX_VMC_CREATE_EXISTS;

    for (slot = 0; slot < 2; ++slot)
        if ((missing & (1u << slot)) && !blank_card(staging[slot], workspace, workspace + NX_VMC_CREATE_CHUNK))
            return NX_VMC_CREATE_PENDING;
    nx_vmc_begin_publish();
    for (slot = 0; slot < 2; ++slot)
        if ((missing & (1u << slot)) && f_rename(staging[slot], published_cards[slot]) != FR_OK)
            return NX_VMC_CREATE_PENDING;
    return NX_VMC_CREATED;
}
#endif
