/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "nexus_sonic_settings.h"
#include "nexus_vmc_create.h"

static const char folder[] = "0:/VMC";
static const char *const pending_cards[] = {"0:/VMC/NX64.NEW", "0:/VMC/NX64-2.NEW"};
static const char *const shared_cards[] = {"0:" NX_SHARED_VMC_FILE, "0:" NX_SHARED_VMC_SLOT2_FILE};

static int existing_card(const char *path, const FILINFO *info)
{
    static const char magic[] = "Sony PS2 Memory Card Format ";
    FIL file;
    char header[sizeof(magic) - 1];
    UINT done;
    int valid;

    if ((info->fattrib & AM_DIR) || info->fsize != NX_SHARED_VMC_BYTES || f_open(&file, path, FA_READ) != FR_OK)
        return NX_VMC_CREATE_IO;
    valid = f_read(&file, header, sizeof(header), &done) == FR_OK && done == sizeof(header) &&
        !memcmp(header, magic, sizeof(header));
    return f_close(&file) == FR_OK && valid ? NX_VMC_CREATE_EXISTS : NX_VMC_CREATE_IO;
}

static int transfer(FIL *file, const struct nx_vmc_create_source *source,
                    unsigned char *original, unsigned char *readback, int writing)
{
    unsigned int offset;
    for (offset = 0; offset < NX_SHARED_VMC_BYTES; offset += NX_VMC_CREATE_CHUNK) {
        UINT done;
        FRESULT result;
        if (source->canceled && source->canceled(source->context))
            return NX_VMC_CREATE_CANCELED;
        if (source->read(source->context, offset, original, NX_VMC_CREATE_CHUNK))
            return NX_VMC_CREATE_SOURCE;
        if (writing) {
            result = f_write(file, original, NX_VMC_CREATE_CHUNK, &done);
            if (result == FR_OK && done != NX_VMC_CREATE_CHUNK)
                return NX_VMC_CREATE_SPACE;
        } else {
            result = f_read(file, readback, NX_VMC_CREATE_CHUNK, &done);
            if (result == FR_OK && (done != NX_VMC_CREATE_CHUNK ||
                memcmp(original, readback, NX_VMC_CREATE_CHUNK)))
                return NX_VMC_CREATE_IO;
        }
        if (result != FR_OK)
            return NX_VMC_CREATE_IO;
    }
    return NX_VMC_CREATED;
}

int nx_vmc_create_shared_slot(const FATFS *volume, const struct nx_vmc_create_source *source,
                             unsigned char workspace[2 * NX_VMC_CREATE_CHUNK], unsigned int slot)
{
    FILINFO info;
    FIL file;
    FRESULT result;
    int status, staged = 0;
    const char *pending, *card;

    if (!source || !workspace || !source->read || source->bytes != NX_SHARED_VMC_BYTES)
        return NX_VMC_CREATE_SOURCE;
    if (!volume || volume->fs_type != FS_EXFAT || slot >= sizeof(shared_cards) / sizeof(shared_cards[0]))
        return NX_VMC_CREATE_IO;
    pending = pending_cards[slot];
    card = shared_cards[slot];
    if (source->canceled && source->canceled(source->context))
        return NX_VMC_CREATE_CANCELED;
    result = f_stat(folder, &info);
    if (result == FR_NO_FILE || result == FR_NO_PATH) {
        if (f_mkdir(folder) != FR_OK)
            return NX_VMC_CREATE_IO;
    } else if (result != FR_OK || !(info.fattrib & AM_DIR)) {
        return NX_VMC_CREATE_IO;
    }
    result = f_stat(card, &info);
    if (result == FR_OK)
        return existing_card(card, &info);
    if (result != FR_NO_FILE)
        return NX_VMC_CREATE_IO;

    result = f_open(&file, pending, FA_WRITE | FA_CREATE_NEW);
    if (result == FR_EXIST)
        return NX_VMC_CREATE_PENDING;
    if (result != FR_OK)
        return NX_VMC_CREATE_IO;
    /* Give both loaders a single contiguous extent and avoid repeated FAT walks. */
    result = f_expand(&file, NX_SHARED_VMC_BYTES, 1);
    status = result == FR_OK ? NX_VMC_CREATED : result == FR_DENIED ? NX_VMC_CREATE_SPACE : NX_VMC_CREATE_IO;
#ifdef NX_VMC_CONSOLE_TRANSACTION
    if (status == NX_VMC_CREATED) status = nx_vmc_stage_shared(&file, source, &staged);
#endif
    if (status == NX_VMC_CREATED && !staged) status = transfer(&file, source, workspace, 0, 1);
    if (f_close(&file) != FR_OK)
        return NX_VMC_CREATE_PENDING;
    if (status != NX_VMC_CREATED)
        goto cleanup;

    if (!staged) {
        if (f_open(&file, pending, FA_READ) != FR_OK)
            return NX_VMC_CREATE_PENDING;
        status = f_size(&file) == NX_SHARED_VMC_BYTES ?
                 transfer(&file, source, workspace, workspace + NX_VMC_CREATE_CHUNK, 0) : NX_VMC_CREATE_IO;
        if (f_close(&file) != FR_OK)
            return NX_VMC_CREATE_PENDING;
        if (status != NX_VMC_CREATED)
            goto cleanup;
    }
    if (source->canceled && source->canceled(source->context)) {
        status = NX_VMC_CREATE_CANCELED;
        goto cleanup;
    }

    /* FatFs rename rejects an existing destination and syncs on success.
     * On a publication error retain recovery state, even if either name exists. */
#ifdef NX_VMC_CONSOLE_TRANSACTION
    nx_vmc_begin_publish();
#endif
    result = f_rename(pending, card);
    if (result != FR_OK)
        return NX_VMC_CREATE_PENDING;
    return NX_VMC_CREATED;

cleanup:
    return f_unlink(pending) == FR_OK ? status : NX_VMC_CREATE_PENDING;
}

int nx_vmc_create_shared(const FATFS *volume, const struct nx_vmc_create_source *source,
                         unsigned char workspace[2 * NX_VMC_CREATE_CHUNK])
{
    return nx_vmc_create_shared_slot(volume, source, workspace, 0);
}
