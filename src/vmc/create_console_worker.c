/* SPDX-License-Identifier: MIT. Create shared cards on the internal exFAT volume. */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "create_journal.h"
#include "nexus_exfat.h"
#include "nexus_layout.h"
#include "nexus_old_linux.h"
#include "nexus_sonic_settings.h"
#include "nexus_vmc.h"
#include "nexus_vmc_fixed.h"
#include "nexus_vmc_create.h"
#include "nexus_vmc_create_console.h"
#include "nexus_vmc_create_preview.h"
#include "diskio.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef NX_VMC_HOST_FIXTURE
#include "internal_device.h"
#endif

static struct nx_vmc_journal job;
static struct nx_exfat checked_volume;
static FATFS volume;
static unsigned char scratch[2 * NX_VMC_CREATE_CHUNK];
static unsigned char blank_map[NX_SHARED_VMC_BYTES / NX_VMC_CREATE_CHUNK];
static unsigned char card_batch[4 * NX_VMC_CREATE_CHUNK];
static nxv_workspace card_work[2];

void nx_vmc_begin_publish(void) { job.publish = 1; }

void nx_vmc_report_step(unsigned char step)
{
#ifdef NX_VMC_HOST_FIXTURE
    if (getenv("NX_VMC_TEST_STEPS") && write(STDOUT_FILENO, &step, 1) != 1) abort();
#else
    (void)send(STDOUT_FILENO, &step, 1, MSG_NOSIGNAL);
#endif
}

#ifdef NX_VMC_HOST_FIXTURE
void nx_vmc_test_write(void)
{
    static unsigned int writes;
    const char *stop = getenv("NX_VMC_TEST_STOP_AFTER");
    if (stop && ++writes == strtoul(stop, 0, 10)) _exit(71);
}
#endif

static int sync_disk(int fd)
{
    nx_vmc_report_step(NXVC_STEP_SYNC);
    if (fsync(fd)) return -1;
#ifndef NX_VMC_HOST_FIXTURE
    {
        unsigned char command[4] = {0xe7, 0, 0, 0}; /* HDIO_DRIVE_CMD, ATA FLUSH CACHE. */
        nx_vmc_report_step(NXVC_STEP_ATA);
        if (ioctl(fd, 0x031f, command) || (command[0] & 0xe9) != 0x40) return -1;
    }
#endif
    return 0;
}

static int barrier(int parent)
{
    nx_vmc_report_step(NXVC_STEP_SYNC);
    return fsync(parent) || sync_disk(job.disk) ? -1 : 0;
}

DSTATUS disk_initialize(BYTE drive) { return drive || job.disk < 0 || job.file < 0 ? STA_NOINIT : 0; }
DSTATUS disk_status(BYTE drive) { return disk_initialize(drive); }
DRESULT disk_read(BYTE drive, BYTE *data, LBA_t lba, UINT count)
{
    if (disk_status(drive) || lba >= job.sectors) return RES_PARERR;
    return nx_vmc_journal_read(&job, (uint32_t)lba, count, data) ? RES_ERROR : RES_OK;
}
DRESULT disk_write(BYTE drive, const BYTE *data, LBA_t lba, UINT count)
{
    if (disk_status(drive) || lba >= job.sectors) return RES_PARERR;
    return nx_vmc_journal_write(&job, (uint32_t)lba, count, data) ? RES_ERROR : RES_OK;
}
DRESULT disk_ioctl(BYTE drive, BYTE command, void *data)
{
    if (disk_status(drive)) return RES_NOTRDY;
    switch (command) {
    case CTRL_SYNC:
        /* FatFs changes only the draft. Direct card staging has its own flush. */
        return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)data = job.sectors; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)data = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

static int disk_at(void *context, uint64_t offset, void *data, size_t size)
{
    return nx_vmc_transfer(*(int *)context, offset, data, size, 0);
}

static uint32_t le32(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int disk_layout(struct nx_reader *reader)
{
    struct nx_hybrid_layout layout;
    uint32_t fingerprint = 2166136261u;
    unsigned int i;
    if (nx_hybrid_layout(reader, &layout) || layout.exfat_offset % 512 ||
        layout.exfat_length % 512 || layout.exfat_length / 512 > 0xffffffffu ||
        layout.exfat_offset / 512 > 0xffffffffu) return -1;
    job.start = layout.exfat_offset / 512;
    job.sectors = layout.exfat_length / 512;
    if (job.sectors <= 24 || disk_at(reader->context, 0, scratch, 1024) ||
        disk_at(reader->context, layout.exfat_offset, scratch + 1024, 24 * 512)) return -1;
    for (i = 0; i < 2; ++i) {
        const unsigned char *boot = scratch + 1024 + i * 12 * 512;
        if (memcmp(boot + 3, "EXFAT   ", 8) || le32(boot + 64) != job.start || le32(boot + 68) ||
            le32(boot + 72) != job.sectors || le32(boot + 76) || (boot[106] & 15) || boot[108] != 9)
            return -1;
    }
    /* Bind recovery to the same APA header and both exFAT boot regions. */
    for (i = 0; i < 1024 + 24 * 512; ++i) fingerprint = (fingerprint ^ scratch[i]) * 16777619u;
    job.fingerprint = fingerprint;
    return 0;
}

static int valid_volume(struct nx_reader *reader)
{
    return nx_exfat_open(&checked_volume, reader, (uint64_t)job.start * 512,
                         (uint64_t)job.sectors * 512) == NX_EX_OK;
}

static int regular(int fd, uint64_t *bytes)
{
#ifdef NX_VMC_HOST_FIXTURE
    struct stat64 st;
    if (fstat64(fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink > 2) return 0;
    *bytes = st.st_size;
#else
    struct nx_linux_metadata st;
    if (nx_linux_fstat64_metadata(fd, &st) || !S_ISREG(st.mode)) return 0;
    *bytes = st.size;
#endif
    return 1;
}

static int template_read(void *context, unsigned int offset, void *out, unsigned int length)
{
    unsigned int block = blank_map[offset / NX_VMC_CREATE_CHUNK];
    if (!block) { memset(out, 255, length); return 0; }
    return nx_vmc_transfer(*(int *)context, sizeof(blank_map) + (block - 1) * NX_VMC_CREATE_CHUNK, out, length, 0);
}

static int valid_template(int fd)
{
    uint64_t bytes;
    uint32_t hash = 2166136261u;
    unsigned int i, block;
    if (fd < 0 || !regular(fd, &bytes) || bytes != sizeof(blank_map) + 17 * NX_VMC_CREATE_CHUNK ||
        nx_vmc_transfer(fd, 0, blank_map, sizeof(blank_map), 0)) return 0;
    for (i = 0; i < sizeof(blank_map); ++i) {
        if (blank_map[i] > 17) return 0;
        hash = (hash ^ blank_map[i]) * 16777619u;
    }
    for (block = 0; block < 17; ++block) {
        if (nx_vmc_transfer(fd, sizeof(blank_map) + block * NX_VMC_CREATE_CHUNK, scratch, NX_VMC_CREATE_CHUNK, 0)) return 0;
        for (i = 0; i < NX_VMC_CREATE_CHUNK; ++i) hash = (hash ^ scratch[i]) * 16777619u;
    }
    return hash == 0x5468cf2du; /* Packed blank-card input pinned by the package. */
}

static int free_card_clusters(const FIL *file, uint32_t sector)
{
    uint32_t first = file->obj.sclust, count, bit, first_byte, bytes;
    const struct nx_exfat *v = &checked_volume;
    if (first < 2 || first - 2 >= v->clusters ||
        (uint64_t)v->heap_sector * v->sector + (uint64_t)(first - 2) * v->cluster_bytes != (uint64_t)sector * 512)
        return 0;
    count = (NX_SHARED_VMC_BYTES + v->cluster_bytes - 1) / v->cluster_bytes;
    if (count > v->clusters - (first - 2)) return 0;
    bit = (first - 2) % 8;
    first_byte = (first - 2) / 8;
    bytes = (bit + count + 7) / 8;
    if (bytes > sizeof(card_batch) || nx_exfat_read(&checked_volume, &v->bitmap, first_byte, card_batch, bytes)) return 0;
    for (; count; ++bit, --count)
        if (card_batch[bit / 8] & (1u << (bit % 8))) return 0;
    return 1;
}

static int transfer_staged(uint32_t sector, const struct nx_vmc_create_source *source, int writing)
{
    uint64_t start = ((uint64_t)job.start + sector) * 512;
    unsigned int offset, part;
    for (offset = 0; offset < NX_SHARED_VMC_BYTES; offset += sizeof(card_batch)) {
        if (source->canceled && source->canceled(source->context)) return NX_VMC_CREATE_CANCELED;
        if (!writing && nx_vmc_transfer(job.disk, start + offset, card_batch, sizeof(card_batch), 0))
            return NX_VMC_CREATE_IO;
        for (part = 0; part < sizeof(card_batch); part += NX_VMC_CREATE_CHUNK) {
            unsigned char *chunk = writing ? card_batch + part : scratch;
            if (source->read(source->context, offset + part, chunk, NX_VMC_CREATE_CHUNK)) return NX_VMC_CREATE_SOURCE;
            if (!writing && memcmp(chunk, card_batch + part, NX_VMC_CREATE_CHUNK)) return NX_VMC_CREATE_IO;
        }
        if (writing) {
            if (nx_vmc_transfer(job.disk, start + offset, card_batch, sizeof(card_batch), 1)) return NX_VMC_CREATE_IO;
#ifdef NX_VMC_HOST_FIXTURE
            nx_vmc_test_write();
#endif
        }
    }
    return NX_VMC_CREATED;
}

int nx_vmc_stage_shared(const FIL *file, const struct nx_vmc_create_source *source, int *staged)
{
    LBA_t sector = clst2sect(file->obj.fs, file->obj.sclust);
    int status;
    /* Fall back to normal FatFs I/O on layouts where a 4 KiB journal page
     * could straddle the card extent and another filesystem object. */
    if (sector > UINT32_MAX || !nx_vmc_journal_can_stage(&job, (uint32_t)sector)) return NX_VMC_CREATED;
    if (!free_card_clusters(file, (uint32_t)sector)) return NX_VMC_CREATE_IO;
    nx_vmc_report_step(NXVC_STEP_WRITE);
    status = transfer_staged((uint32_t)sector, source, 1);
    if (status != NX_VMC_CREATED) return status;
    if (sync_disk(job.disk)) return NX_VMC_CREATE_IO;
    nx_vmc_report_step(NXVC_STEP_READBACK);
    status = transfer_staged((uint32_t)sector, source, 0);
    if (status == NX_VMC_CREATED) {
        job.staged_sector = (uint32_t)sector;
        *staged = 1;
    }
    return status;
}

/* A resumed transaction has no in-process verification proof. Verify the
 * staged bytes against the pinned blank template before replaying metadata. */
static int verify_staged_card(uint32_t sector, const char *template)
{
    int fd = open(template, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    struct nx_vmc_create_source source = {&fd, NX_SHARED_VMC_BYTES, template_read, 0};
    int result = -1;
    if (valid_template(fd)) {
        nx_vmc_report_step(NXVC_STEP_READBACK);
        result = transfer_staged(sector, &source, 0);
    }
    if (fd >= 0) close(fd);
    return result;
}

static int finish_published(struct nx_reader *reader, const char *active, int parent, const char *template)
{
    if (nx_vmc_journal_apply(&job, sync_disk, verify_staged_card, template)) return -1;
    nx_vmc_report_step(NXVC_STEP_VOLUME);
    if (!valid_volume(reader)) return -1;
    if (unlink(active) || barrier(parent)) return -1;
    return 0;
}

enum card_operation { LEGACY_PS2, LEGACY_PS1, FIXED_PS2_SLOT1, FIXED_PS2_SLOT2, FIXED_PS1, EDIT_SAVE, DISC_SETS, RECOVER_ONLY };

struct save_edit {
    const char *name;
    unsigned int slot;
    enum nxv_save_operation operation;
};

static int read_card(void *context,nxv_u64 offset,void *data,nxv_u32 bytes)
{
    FIL *file=context;
    UINT done;
    return offset<=f_size(file) && bytes<=f_size(file)-offset &&
        f_lseek(file,(FSIZE_t)offset)==FR_OK && f_read(file,data,bytes,&done)==FR_OK && done==bytes?(int)bytes:-1;
}

static int write_card(void *context,nxv_u64 offset,const void *data,nxv_u32 bytes)
{
    FIL *file=context;
    UINT done;
    return offset<=f_size(file) && bytes<=f_size(file)-offset &&
        f_lseek(file,(FSIZE_t)offset)==FR_OK && f_write(file,data,bytes,&done)==FR_OK && done==bytes?0:-1;
}

static int owned_card(void *context) { return context!=0; }

static int inspect_card(FIL *file,unsigned int work,nxv_card **card)
{
    nxv_source source={file,f_size(file),read_card,owned_card,0};
    int status=nxv_begin(&card_work[work],&source,work+1,card);
    while(status==NXV_MORE) status=nxv_step(*card,8);
    return status;
}

static int edit_save(const struct save_edit *edit)
{
    static const char *const paths[]=NXV_FIXED_PATHS("0:");
    FIL files[2];
    nxv_card *cards[2]={0,0};
    unsigned int count=edit->operation==NXV_SAVE_DELETE?1:2,i,opened=0;
    nxv_u32 expected=edit->slot<2?NXV_IMAGE64_BYTES:NXV_PS1_IMAGE_BYTES;
    int status=NXV_IO;
    const char *stage="open card";
    for(i=0;i<count;++i) {
        BYTE mode=(BYTE)(FA_READ|(i || edit->operation!=NXV_SAVE_COPY?FA_WRITE:0));
        if(f_open(&files[i],paths[edit->slot^i],mode)!=FR_OK) goto done;
        ++opened;
        stage="validate card";
        if(f_size(&files[i])!=expected) goto done;
        status=inspect_card(&files[i],i,&cards[i]);
        if(status!=NXV_OK) goto done;
        status=NXV_IO;
        stage="open card";
    }
    stage="edit save";
    /* All card changes publish after the edit has been checked in the draft. */
    nx_vmc_begin_publish();
    status=nxv_edit_save(cards[0],edit->name,write_card,cards[1],write_card,edit->operation);
    if(status!=NXV_OK) goto done;
    stage="verify draft";
    for(i=0;i<count;++i)
        if(f_sync(&files[i])!=FR_OK || inspect_card(&files[i],i,&cards[i])!=NXV_OK) {
            status=NXV_IO;
            break;
        }
done:
    while(opened) if(f_close(&files[--opened])!=FR_OK) status=NXV_IO;
    if(status==NXV_OK) return NX_VMC_CREATED;
    if(status==NXV_STALE) return NX_VMC_CREATE_EXISTS;
    if(status==NXV_LIMIT) return NX_VMC_CREATE_SPACE;
    fprintf(stderr,"Nexus save edit failed during %s (card %u, status %d).\n",stage,edit->slot+1,status);
    return NX_VMC_CREATE_IO;
}

#ifndef NX_PS1_SET_TRANSACTION
static int parse_edit(char *const argv[],struct save_edit *edit)
{
    static const char *const operations[]={"copy","move","delete"};
    unsigned int i;
    for(i=0;i<sizeof(operations)/sizeof(operations[0]);++i) if(!strcmp(argv[0],operations[i])) break;
    if(i>=sizeof(operations)/sizeof(operations[0]) || strlen(argv[1])!=1 ||
       argv[1][0]<'0' || argv[1][0]>='0'+NXV_FIXED_COUNT || !*argv[2] || strlen(argv[2])>32 ||
       strchr(argv[2],'/') || strchr(argv[2],'\\') || !strcmp(argv[2],".") || !strcmp(argv[2],"..")) return 0;
    edit->operation=(enum nxv_save_operation)i;
    edit->slot=(unsigned int)(argv[1][0]-'0');
    edit->name=argv[2];
    return 1;
}
#endif

static int run(const char *device, const char *state, const char *template, enum card_operation operation,
               const struct save_edit *edit, int (*publish)(struct nx_exfat *,void *), void *context)
{
    char active[1024], draft[1024];
    struct nx_reader reader;
    struct nx_vmc_create_source source;
    uint64_t bytes;
    int parent = -1, card = -1, result = NX_VMC_CREATE_IO, status;
    int ps1 = operation == LEGACY_PS1 || operation == FIXED_PS1;
    job.disk = job.file = -1;
    job.staged_sector = 0;
    if (strlen(state) + sizeof("/card-create.txn") > sizeof(active)) return result;
    sprintf(active, "%s/card-create.txn", state);
    sprintf(draft, "%s/card-create.tmp", state);
    nx_vmc_report_step(NXVC_STEP_DEVICE);
    parent = open(state, O_RDONLY | O_NOFOLLOW | O_DIRECTORY);
    if (parent < 0) goto done;
    job.disk = open(device, O_RDWR | O_NOFOLLOW | O_NONBLOCK);
    if (job.disk < 0) goto done;
#ifdef NX_VMC_HOST_FIXTURE
    if (!regular(job.disk, &bytes)) goto done;
#else
    {
        struct nx_linux_metadata st;
        unsigned long long size;
        if (!expected_mounts() || nx_linux_fstat64_metadata(job.disk, &st) || !S_ISBLK(st.mode) ||
            st.rdevice != NX_MMCE_INTERNAL_RDEV || nx_linux_block_capacity(job.disk, &size)) goto done;
        bytes = size;
    }
#endif
    reader.context = &job.disk; reader.size = bytes; reader.read_at = disk_at;
    nx_vmc_report_step(NXVC_STEP_LAYOUT);
    if (disk_layout(&reader) || barrier(parent)) goto done;
    job.file = open(active, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (job.file >= 0) {
        result = NX_VMC_CREATE_PENDING;
        if (!regular(job.file, &bytes) || finish_published(&reader, active, parent, template)) goto done;
        close(job.file); job.file = -1;
        if (operation < FIXED_PS2_SLOT1 && job.mode == (uint32_t)ps1) {
            result = NX_VMC_CREATED;
            goto done;
        }
        result = NX_VMC_CREATE_IO;
    } else if (errno != ENOENT) {
        result = NX_VMC_CREATE_PENDING;
        goto done;
    }
    if (operation == RECOVER_ONLY) { result=NX_VMC_CREATED; goto done; }
    nx_vmc_report_step(NXVC_STEP_VOLUME);
    if (!valid_volume(&reader)) goto done;
    if (!ps1 && operation != EDIT_SAVE && operation != DISC_SETS) {
        nx_vmc_report_step(NXVC_STEP_TEMPLATE);
        result = NX_VMC_CREATE_SOURCE;
        card = open(template, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        if (!valid_template(card)) goto done;
    }
    result = NX_VMC_CREATE_IO;
    nx_vmc_report_step(NXVC_STEP_PLAN);
    /* A draft left before link() has only changed unallocated card bytes. */
    if (unlink(draft) && errno != ENOENT) goto done;
    job.file = open(draft, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (job.file < 0 || nx_vmc_journal_init(&job) || f_mount(&volume, "0:", 1) != FR_OK) goto discard;
    source.context = &card; source.bytes = NX_SHARED_VMC_BYTES; source.read = template_read; source.canceled = 0;
    if (operation == DISC_SETS) status = publish(&checked_volume,context);
    else if (operation == EDIT_SAVE) status = edit_save(edit);
    else if (operation == FIXED_PS1) status = nx_vmc_provision_ps1_pair(&volume, scratch);
    else if (ps1) status = nx_vmc_create_ps1_pair(&volume, scratch);
    else status = nx_vmc_create_shared_slot(&volume, &source, scratch, operation == FIXED_PS2_SLOT2);
    if (f_mount(0, "0:", 0) != FR_OK) goto discard;
    if (status != NX_VMC_CREATED) { result = status; goto discard; }
    job.mode = operation==DISC_SETS?NX_JOURNAL_DISC_SETS:(uint32_t)ps1;
    nx_vmc_report_step(NXVC_STEP_SEAL);
    if (nx_vmc_journal_seal(&job) || link(draft, active)) goto discard;
    result = NX_VMC_CREATE_PENDING;
    if (unlink(draft) || barrier(parent) || finish_published(&reader, active, parent, template)) goto done;
    result = NX_VMC_CREATED;
    goto done;
discard:
    unlink(draft);
done:
    if (job.file >= 0) close(job.file);
    if (job.disk >= 0) close(job.disk);
    if (card >= 0) close(card);
    if (parent >= 0) close(parent);
    return result;
}

#ifndef NX_VMC_HOST_FIXTURE
static int writer_enabled(void)
{
    static const char token[] = NXVC_CREATE_TOKEN;
    int fd=open(NXVC_CREATE_ENABLED,O_RDONLY|O_NOFOLLOW|O_NONBLOCK),n;
    if(fd<0)return 0;
    n=read(fd,scratch,sizeof(token));close(fd);
    return n==sizeof(token)-1&&!memcmp(scratch,token,sizeof(token)-1);
}
#endif
#ifdef NX_PS1_SET_TRANSACTION
/* The caller holds the PS1 worker lock throughout the scan and publication. */
int nx_ps1_volume_transaction(const char *device,const char *state,const char *template,
                             int (*publish)(struct nx_exfat *,void *),void *context)
{
    int status;
#ifndef NX_VMC_HOST_FIXTURE
    int locks[4];unsigned i;
    if(!writer_enabled()||!take_internal_locks_except(locks,2))return -1;
#endif
    status=run(device,state,template,publish?DISC_SETS:RECOVER_ONLY,0,publish,context);
#ifndef NX_VMC_HOST_FIXTURE
    for(i=0;i<4;++i)if(locks[i]>=0)close(locks[i]);
#endif
    return status==NX_VMC_CREATED||status==NX_VMC_CREATE_EXISTS?0:-1;
}
#else
static int provision_fixed(const char *device, const char *state, const char *template)
{
    static const enum card_operation operations[] = {FIXED_PS1, FIXED_PS2_SLOT1, FIXED_PS2_SLOT2};
    unsigned int i;
    int created = 0;
    for (i = 0; i < sizeof(operations) / sizeof(operations[0]); ++i) {
        int status = run(device, state, template, operations[i], 0, 0, 0);
        if (status == NX_VMC_CREATED) created = 1;
        else if (status != NX_VMC_CREATE_EXISTS) return status;
    }
    return created ? NX_VMC_CREATED : NX_VMC_CREATE_EXISTS;
}

int main(int argc, char **argv)
{
    struct save_edit edit;
#ifdef NX_VMC_HOST_FIXTURE
    if (argc == 8 && !strcmp(argv[4], NXVC_EDIT_SAVE_ARG) && parse_edit(argv+5,&edit))
        return run(argv[1],argv[2],argv[3],EDIT_SAVE,&edit,0,0);
    if (argc == 5 && !strcmp(argv[4], NXVC_PROVISION_FIXED_ARG))
        return provision_fixed(argv[1], argv[2], argv[3]);
    if (argc != 4 && (argc != 5 || strcmp(argv[4], NXVP_CREATE_PS1_ARG))) return NX_VMC_CREATE_IO;
    return run(argv[1], argv[2], argv[3], argc == 5 ? LEGACY_PS1 : LEGACY_PS2, 0,0,0);
#else
    int locks[4], result;
    unsigned int i;
    int editing=argc==5 && !strcmp(argv[1],NXVC_EDIT_SAVE_ARG) && parse_edit(argv+2,&edit);
    int ps1 = argc == 2 && !strcmp(argv[1], NXVP_CREATE_PS1_ARG);
    int fixed = argc == 2 && !strcmp(argv[1], NXVC_PROVISION_FIXED_ARG);
    if (argc != 1 && !ps1 && !fixed && !editing) return NX_VMC_CREATE_IO;
    nx_vmc_report_step(NXVC_STEP_START);
    if(!writer_enabled())return NX_VMC_CREATE_IO;
    (void)nice(10);
    nx_vmc_report_step(NXVC_STEP_LOCKS);
    if (!take_internal_locks(locks)) return NX_VMC_CREATE_IO;
    result = fixed ? provision_fixed(NXV_FIXED_DEVICE, "/opt0/bn/nexus/vmc", NXVP_CREATE_CARD) :
        run(NXV_FIXED_DEVICE, "/opt0/bn/nexus/vmc", NXVP_CREATE_CARD,
            editing?EDIT_SAVE:ps1?LEGACY_PS1:LEGACY_PS2, editing?&edit:0,0,0);
    for (i = 0; i < sizeof(locks) / sizeof(locks[0]); ++i) close(locks[i]);
    return result;
#endif
}
#endif
