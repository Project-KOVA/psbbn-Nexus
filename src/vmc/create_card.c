/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "nexus_sonic_settings.h"
#include "nexus_vmc_create.h"

static const char folder[] = "0:/VMC";
static const char pending[] = "0:/VMC/NX64.NEW";
static const char card[] = "0:/VMC/NEXUS64.bin";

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

int nx_vmc_create_shared(const FATFS *volume, const struct nx_vmc_create_source *source,
                         unsigned char workspace[2 * NX_VMC_CREATE_CHUNK])
{
    FILINFO info;
    FIL file;
    FRESULT result;
    int status;

    if (!source || !workspace || !source->read || source->bytes != NX_SHARED_VMC_BYTES)
        return NX_VMC_CREATE_SOURCE;
    if (!volume || volume->fs_type != FS_EXFAT)
        return NX_VMC_CREATE_IO;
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
        return NX_VMC_CREATE_EXISTS;
    if (result != FR_NO_FILE)
        return NX_VMC_CREATE_IO;

    result = f_open(&file, pending, FA_WRITE | FA_CREATE_NEW);
    if (result == FR_EXIST)
        return NX_VMC_CREATE_PENDING;
    if (result != FR_OK)
        return NX_VMC_CREATE_IO;
    /* Give both loaders a single contiguous extent and avoid repeated FAT walks. */
    result = f_expand(&file, NX_SHARED_VMC_BYTES, 1);
    if (result == FR_OK) status = transfer(&file, source, workspace, 0, 1);
    else status = result == FR_DENIED ? NX_VMC_CREATE_SPACE : NX_VMC_CREATE_IO;
    if (f_close(&file) != FR_OK)
        return NX_VMC_CREATE_PENDING;
    if (status != NX_VMC_CREATED)
        goto cleanup;

    if (f_open(&file, pending, FA_READ) != FR_OK)
        return NX_VMC_CREATE_PENDING;
    status = f_size(&file) == NX_SHARED_VMC_BYTES ?
             transfer(&file, source, workspace, workspace + NX_VMC_CREATE_CHUNK, 0) : NX_VMC_CREATE_IO;
    if (f_close(&file) != FR_OK)
        return NX_VMC_CREATE_PENDING;
    if (status != NX_VMC_CREATED)
        goto cleanup;
    if (source->canceled && source->canceled(source->context)) {
        status = NX_VMC_CREATE_CANCELED;
        goto cleanup;
    }

    /* FatFs rename rejects an existing destination and syncs on success.
     * On a publication error retain recovery state, even if either name exists. */
    result = f_rename(pending, card);
    if (result != FR_OK)
        return NX_VMC_CREATE_PENDING;
    return NX_VMC_CREATED;

cleanup:
    return f_unlink(pending) == FR_OK ? status : NX_VMC_CREATE_PENDING;
}
