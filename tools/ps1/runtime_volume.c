/* SPDX-License-Identifier: MIT. Test tooling for ordinary image files only. */
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ff.h"
#include "diskio.h"
#include "nexus_ps1.h"

static int disk;
static off_t base;
static LBA_t sectors;
static FATFS volume;
static unsigned char buffer[65536];

DSTATUS disk_initialize(BYTE drive) { return drive ? STA_NOINIT : 0; }
DSTATUS disk_status(BYTE drive) { return disk_initialize(drive); }
DRESULT disk_read(BYTE drive, BYTE *out, LBA_t lba, UINT count)
{
    if (drive || lba >= sectors || count > sectors-lba) return RES_PARERR;
    size_t bytes = count * 512u;
    return pread(disk, out, bytes, base + (off_t)lba*512) == (ssize_t)bytes ? RES_OK : RES_ERROR;
}
DRESULT disk_write(BYTE drive, const BYTE *data, LBA_t lba, UINT count)
{
    if (drive || lba >= sectors || count > sectors-lba) return RES_PARERR;
    size_t bytes = count * 512u;
    return pwrite(disk, data, bytes, base + (off_t)lba*512) == (ssize_t)bytes ? RES_OK : RES_ERROR;
}
DRESULT disk_ioctl(BYTE drive, BYTE cmd, void *out)
{
    if (drive) return RES_PARERR;
    switch (cmd) {
    case CTRL_SYNC: return fsync(disk) ? RES_ERROR : RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)out = sectors; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)out = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

static void put(const char *path, const char *input)
{
    FILE *source = fopen(input, "rb");
    FIL dest;
    assert(source && f_open(&dest, path, FA_WRITE | FA_CREATE_NEW) == FR_OK);
    size_t bytes;
    UINT written;
    while ((bytes = fread(buffer, 1, sizeof(buffer), source)))
        assert(f_write(&dest, buffer, bytes, &written) == FR_OK && written == bytes);
    assert(!ferror(source) && fclose(source) == 0 && f_close(&dest) == FR_OK);
}

int main(int argc, char **argv)
{
    struct stat info;
    assert(argc == 5 || argc == 9 || argc == 10 || argc == 12 || argc == 13 || argc == 14);
    int add_rayman = argc == 5 && !strcmp(argv[1], "add-rayman");
    int read_set = argc == 5 && !strcmp(argv[1], "read-set");
    int read_only = read_set || (argc == 5 && !strcmp(argv[1], "read"));
    int add_set = argc == 5 && !strcmp(argv[1], "add-set");
    int park_set = argc == 5 && !strcmp(argv[1], "park-fixture-set");
    int numbered = (argc == 12 || argc == 14) && !strcmp(argv[1], "seed-numbered");
    int disc_set = numbered || ((argc == 12 || argc == 13) && !strcmp(argv[1], "seed-set"));
    assert(read_only || add_set || add_rayman || park_set || disc_set ||
           ((argc == 9 || argc == 10) && !strcmp(argv[1], "seed")));
    char *end;
    base = strtoll(argv[3], &end, 10);
    assert(!*end && base > 0 && !(base & 511));
    assert(lstat(argv[2], &info) == 0 && S_ISREG(info.st_mode) && info.st_size > base);
    disk = open(argv[2], (read_only ? O_RDONLY : O_RDWR) | O_NOFOLLOW);
    assert(disk >= 0 && fstat(disk, &info) == 0 && S_ISREG(info.st_mode));
    off_t length = info.st_size - base;
    assert(length == 1024ll*1024*1024 ||
           ((disc_set || read_only || add_set || add_rayman || park_set) && length == 2ll*1024*1024*1024));
    sectors = length / 512;
    if (add_rayman) {
        assert(f_mount(&volume, "0:", 1) == FR_OK && volume.fs_type == FS_EXFAT);
        put("0:/POPS/Rayman.VCD", argv[4]);
        assert(disk_ioctl(0, CTRL_SYNC, NULL) == RES_OK);
    } else if (add_set || park_set) {
        char dest[96], parked[96];
        FIL file;
        const char *name = strrchr(argv[4], '/');
        assert(name && strlen(++name)==68 && strspn(name,"0123456789abcdef")==64 && !strcmp(name+64,".bin"));
        assert(stat(argv[4],&info)==0 && S_ISREG(info.st_mode) && info.st_size==1408);
        snprintf(dest,sizeof(dest),"0:/POPS/NEXUS_DISCSETS/%s",name);
        snprintf(parked,sizeof(parked),"0:/POPS/NEXUS_V05_SETS/%s",name);
        assert(f_mount(&volume,"0:",1)==FR_OK && volume.fs_type==FS_EXFAT);
        FRESULT status=f_open(&file,dest,FA_READ);
        int already_parked=park_set && status==FR_NO_FILE;
        if(already_parked)status=f_open(&file,parked,FA_READ);
        if(add_set && status==FR_NO_FILE) put(dest,argv[4]);
        else {
            UINT count;
            unsigned char expected[1408];
            FILE *source=fopen(argv[4],"rb");
            assert(status==FR_OK && source && fread(expected,1,sizeof(expected),source)==sizeof(expected));
            assert(f_size(&file)==sizeof(expected) && f_read(&file,buffer,sizeof(expected),&count)==FR_OK &&
                   count==sizeof(expected) && !memcmp(buffer,expected,count));
            assert(f_close(&file)==FR_OK && fclose(source)==0);
            if(park_set&&!already_parked){
                status=f_mkdir("0:/POPS/NEXUS_V05_SETS");
                assert(status==FR_OK||status==FR_EXIST);
                assert(f_rename(dest,parked)==FR_OK);
            }
        }
    } else if (read_set) {
        FIL file;
        UINT count;
        char path[96];
        assert(strlen(argv[4])==64 && strspn(argv[4],"0123456789abcdef")==64);
        snprintf(path,sizeof(path),"0:/POPS/NEXUS_DISCSETS/%s.bin",argv[4]);
        assert(f_mount(&volume,"0:",1)==FR_OK && volume.fs_type==FS_EXFAT);
        assert(f_open(&file,path,FA_READ)==FR_OK && f_size(&file)==1408);
        assert(f_read(&file,buffer,1408,&count)==FR_OK && count==1408 && fwrite(buffer,1,count,stdout)==count);
        assert(f_close(&file)==FR_OK && fflush(stdout)==0);
    } else if (read_only) {
        FIL file;
        UINT count;
        assert(f_mount(&volume, "0:", 1) == FR_OK && volume.fs_type == FS_EXFAT);
        assert(!strncmp(argv[4], "0:/POPS/CARDS/", sizeof("0:/POPS/CARDS/")-1));
        assert(f_open(&file, argv[4], FA_READ) == FR_OK && f_size(&file) == 131072u);
        for (unsigned i = 0; i < 2; ++i)
            assert(f_read(&file, buffer, sizeof(buffer), &count) == FR_OK && count == sizeof(buffer) &&
                   fwrite(buffer, 1, count, stdout) == count);
        assert(f_close(&file) == FR_OK && fflush(stdout) == 0);
    } else {
        const MKFS_PARM config = {.fmt=FM_EXFAT|FM_SFD, .n_fat=1, .au_size=32768};
        assert(f_mkfs("0:", &config, buffer, sizeof(buffer)) == FR_OK);
        assert(f_mount(&volume, "0:", 1) == FR_OK && volume.fs_type == FS_EXFAT);
        assert(f_mkdir("0:/POPS") == FR_OK && f_mkdir("0:/POPS/CARDS") == FR_OK);
        assert(f_mkdir("0:" NX_PS1_SHARED_DIR) == FR_OK);
        assert(f_mkdir("0:/POPS/CARDS/NX_0000000000000001") == FR_OK);
        if (disc_set) {
            char dest[96];
            const char *name = strrchr(argv[10], '/');
            if (!numbered) {
                assert(name && strlen(++name)==68 && strspn(name,"0123456789abcdef")==64 && !strcmp(name+64,".bin"));
                snprintf(dest,sizeof(dest),"0:/POPS/NEXUS_DISCSETS/%s",name);
                assert(f_mkdir("0:/POPS/NEXUS_DISCSETS")==FR_OK);
                put(dest,argv[10]);
            }
            put("0:/POPS/Final Fantasy IX (Disc 1).VCD", argv[4]);
            put("0:/POPS/Final Fantasy IX (Disc 2).VCD", argv[9]);
            if(numbered&&argc==14) {
                put("0:/POPS/Final Fantasy IX (Disc 3).VCD",argv[12]);
                put("0:/POPS/Final Fantasy IX (Disc 4).VCD",argv[13]);
            }
        } else put("0:/POPS/Tekken 3.VCD", argv[4]);
        put("0:/POPS/POPS.ELF", argv[5]);
        put("0:/POPS/IOPRP252.IMG", argv[6]);
        put("0:/POPS/PSXCORE.VOLUME", argv[7]);
        put("0:" NX_PS1_SHARED_DIR "/card0.vmc", disc_set ? argv[11] : argv[8]);
        put("0:" NX_PS1_SHARED_DIR "/card1.vmc", argv[8]);
        if (!numbered) {
            put("0:/POPS/CARDS/NX_0000000000000001/card0.vmc", argv[8]);
            put("0:/POPS/CARDS/NX_0000000000000001/card1.vmc", argv[8]);
        }
        if (argc == 10 || argc == 13) {
            const char *cover = argv[argc - 1];
            assert(f_mkdir("0:/ART") == FR_OK && f_mkdir("0:/ART/PSBBN") == FR_OK);
            if (disc_set) {
                put("0:/ART/PSBBN/SLUS_012.51.png", cover);
                put("0:/ART/PSBBN/SLUS_012.95.png", cover);
            } else put("0:/ART/PSBBN/SLUS_004.02.png", cover);
        }
        assert(fsync(disk) == 0);
    }
    assert(f_mount(0, "0:", 0) == FR_OK && close(disk) == 0);
    return 0;
}
