/* SPDX-License-Identifier: MIT. Bounded, single-writer exFAT redo log. */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
#include "create_journal.h"
#include "nexus_sonic_settings.h"
#include "nexus_vmc_create_console.h"
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

enum { SECTOR = 512, SECTORS = 8, PAGE_BYTES = SECTOR * SECTORS,
       PAGES = 18432, BUCKETS = 32768, FIRST_DATA_SECTOR = 24,
       PLAN_PAGES = 4, RECORD_BATCH = 16, STAGED_PS2 = 2,
       CARD_SECTORS = NX_SHARED_VMC_BYTES / SECTOR };
#define MAGIC 0x314a564eu /* NVJ1, all fields native little-endian uint32_t. */

struct header {
    uint32_t magic, start, sectors, fingerprint, mode, used, checksum, integrity;
};
struct record {
    uint32_t page, publish, checksum;
    unsigned char before[PAGE_BYTES], after[PAGE_BYTES];
};
static uint32_t keys[PAGES], buckets[BUCKETS];
static unsigned char publication[PAGES];
static struct record record;
static struct record records[RECORD_BATCH];
static unsigned char planned_before[PLAN_PAGES * PAGE_BYTES];
static unsigned char current[PAGE_BYTES];

static uint32_t checksum(uint32_t seed, const void *value, unsigned int bytes)
{
    const unsigned char *p = value;
    while (bytes--) seed = (seed ^ *p++) * 16777619u;
    return seed;
}

/* FNV-1a xors each byte into the low eight bits. For a run of identical
 * bytes, the high part of the seed is multiplied by prime^length. The low
 * byte selects the remaining contribution. Double the run twelve times to
 * calculate the exact existing checksum for a 4096-byte fill page. */
static uint32_t checksum_page(uint32_t seed, const unsigned char *data)
{
    static unsigned char fills[2][PAGE_BYTES];
    static uint32_t contributions[2][256], multiplier[2];
    unsigned int byte = data[0], index = byte != 0;
    if ((byte != 0 && byte != 255) || data[PAGE_BYTES - 1] != byte)
        return checksum(seed, data, PAGE_BYTES);
    if (!multiplier[index]) {
        uint32_t next[256], factor = 16777619u;
        unsigned int i, length;
        if (index) memset(fills[index], 255, PAGE_BYTES);
        for (i = 0; i < 256; ++i) contributions[index][i] = (i ^ byte) * factor;
        for (length = 1; length < PAGE_BYTES; length *= 2) {
            for (i = 0; i < 256; ++i) {
                uint32_t value = contributions[index][i];
                next[i] = (value & ~255u) * factor + contributions[index][value & 255u];
            }
            memcpy(contributions[index], next, sizeof(next));
            factor *= factor;
        }
        multiplier[index] = factor;
    }
    if (memcmp(data, fills[index], PAGE_BYTES)) return checksum(seed, data, PAGE_BYTES);
    return (seed & ~255u) * multiplier[index] + contributions[index][seed & 255u];
}

int nx_vmc_transfer(int fd, uint64_t offset, void *data, unsigned int bytes, int writing)
{
    unsigned int done = 0;
#ifndef NX_VMC_HOST_FIXTURE
    static unsigned int transfers;
    /* Let the dashboard run between batches of raw and journal I/O. */
    if (!(++transfers & 255u)) usleep(1000);
#endif
    while (done < bytes) {
        ssize_t n = writing ? pwrite64(fd, (char *)data + done, bytes - done, (off64_t)(offset + done)) :
                              pread64(fd, (char *)data + done, bytes - done, (off64_t)(offset + done));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        done += n;
    }
    return 0;
}

static unsigned int bucket(uint32_t page)
{
    unsigned int slot = (page * 2654435761u) >> 17;
    while (buckets[slot] && keys[buckets[slot] - 1] != page)
        slot = (slot + 1) & (BUCKETS - 1);
    return slot;
}

static unsigned int page_bytes(const struct nx_vmc_journal *j, uint32_t page)
{
    return (j->sectors - page >= SECTORS ? SECTORS : j->sectors - page) * SECTOR;
}

static uint64_t at_record(unsigned int index)
{
    return sizeof(struct header) + (uint64_t)index * sizeof(record);
}

static int page_io(const struct nx_vmc_journal *j, uint32_t page, void *data, int write)
{
    return nx_vmc_transfer(j->disk, ((uint64_t)j->start + page) * SECTOR,
                           data, page_bytes(j, page), write);
}

static int card_extent_valid(const struct nx_vmc_journal *j, uint32_t sector)
{
    return sector >= FIRST_DATA_SECTOR && !(sector % SECTORS) &&
           sector < j->sectors && CARD_SECTORS <= j->sectors - sector;
}

static int card_page(uint32_t first, uint32_t page)
{
    return page >= first && page - first < CARD_SECTORS;
}

int nx_vmc_journal_can_stage(const struct nx_vmc_journal *j, uint32_t sector)
{
    unsigned int i;
    if (!card_extent_valid(j, sector)) return 0;
    for (i = 0; i < j->used; ++i)
        if (card_page(sector, keys[i])) return 0;
    return 1;
}

int nx_vmc_journal_init(struct nx_vmc_journal *j)
{
    struct header empty;
    memset(&empty, 0, sizeof(empty));
    memset(buckets, 0, sizeof(buckets));
    j->used = j->publish = j->staged_sector = 0;
    return nx_vmc_transfer(j->file, 0, &empty, sizeof(empty), 1);
}

static int overlay(struct nx_vmc_journal *j, uint32_t sector, unsigned int count, void *data, int write)
{
    unsigned char *p = data;
    uint32_t first = sector;
    int buffered = 0;
    if (!count || sector >= j->sectors || count > j->sectors - sector ||
        (write && sector < FIRST_DATA_SECTOR)) return -1;
    /* Capture newly allocated pages together before switching to the journal. */
    if (write && !(sector % SECTORS) && !(count % SECTORS) &&
        count > SECTORS && count <= PLAN_PAGES * SECTORS) {
        unsigned int i;
        for (i = 0; i < count && !buckets[bucket(sector + i)]; i += SECTORS) {}
        if (i == count) {
            if (nx_vmc_transfer(j->disk, ((uint64_t)j->start + sector) * SECTOR,
                                planned_before, count * SECTOR, 0)) return -1;
            buffered = 1;
        }
    }
    while (count) {
        uint32_t page = sector & ~(uint32_t)(SECTORS - 1);
        unsigned int skip = sector - page, take = SECTORS - skip;
        unsigned int slot = bucket(page), id = buckets[slot];
        unsigned int bytes;
        if (take > count) take = count;
        bytes = take * SECTOR;
        if (id) {
            if (nx_vmc_transfer(j->file, at_record(id - 1), &record, sizeof(record), 0) ||
                record.page != page) return -1;
        } else if (write) {
            if (j->used == PAGES) return -1;
            memset(&record, 0, sizeof(record));
            record.page = page;
            if (buffered) memcpy(record.before, planned_before + (page - first) * SECTOR, PAGE_BYTES);
            else if (page_io(j, page, record.before, 0)) return -1;
            memcpy(record.after, record.before, PAGE_BYTES);
            keys[j->used++] = page;
            id = buckets[slot] = j->used;
        }
        if (write) {
            memcpy(record.after + skip * SECTOR, p, bytes);
            record.publish = j->publish;
            record.checksum = checksum_page(record.page ^ record.publish, record.before);
            record.checksum = checksum_page(record.checksum, record.after);
            if (nx_vmc_transfer(j->file, at_record(id - 1), &record, sizeof(record), 1)) return -1;
        } else if (id) {
            memcpy(p, record.after + skip * SECTOR, bytes);
        } else if (nx_vmc_transfer(j->disk, ((uint64_t)j->start + sector) * SECTOR, p, bytes, 0)) {
            return -1;
        }
        p += bytes;
        sector += take;
        count -= take;
    }
    return 0;
}

int nx_vmc_journal_read(struct nx_vmc_journal *j, uint32_t sector, unsigned int count, void *data)
{
    return overlay(j, sector, count, data, 0);
}

int nx_vmc_journal_write(struct nx_vmc_journal *j, uint32_t sector, unsigned int count, const void *data)
{
    return overlay(j, sector, count, (void *)data, 1);
}

static int read_records(const struct nx_vmc_journal *j, unsigned int index, unsigned int count)
{
    unsigned int i;
    if (nx_vmc_transfer(j->file, at_record(index), records, count * sizeof(record), 0)) return -1;
    for (i = 0; i < count; ++i) {
        const struct record *entry = &records[i];
        uint32_t sum;
        if (entry->page < FIRST_DATA_SECTOR || entry->page >= j->sectors ||
            entry->page % SECTORS || entry->publish > 1) return -1;
        sum = checksum_page(entry->page ^ entry->publish, entry->before);
        if (checksum_page(sum, entry->after) != entry->checksum) return -1;
    }
    return 0;
}

static unsigned int batch_count(unsigned int first, unsigned int used, unsigned int pass)
{
    unsigned int count = used - first, n;
    if (count > RECORD_BATCH) count = RECORD_BATCH;
    if (pass != 1 && pass != 2) return count;
    for (n = 0; n < count && publication[first + n] == pass - 1; ++n) {}
    return n;
}

int nx_vmc_journal_seal(struct nx_vmc_journal *j)
{
    struct header h;
    unsigned int i, n, count, publishing = 0;
    if (!j->used) return -1;
    h.magic = MAGIC; h.start = j->start; h.sectors = j->sectors; h.fingerprint = j->fingerprint;
    h.mode = j->mode; h.used = j->used; h.checksum = MAGIC;
    if (j->staged_sector) {
        if (j->mode || !nx_vmc_journal_can_stage(j, j->staged_sector)) return -1;
        /* Mode 2 appends the staged PS2 extent to the original record layout.
         * Modes 0 and 1 retain the original PS2 and PS1 recovery format. */
        h.mode = STAGED_PS2;
        h.checksum = checksum(h.checksum, &j->staged_sector, sizeof(j->staged_sector));
        if (nx_vmc_transfer(j->file, at_record(h.used), &j->staged_sector, sizeof(j->staged_sector), 1)) return -1;
    }
    for (i = 0; i < j->used; i += count) {
        count = batch_count(i, j->used, 0);
        if (read_records(j, i, count)) return -1;
        for (n = 0; n < count; ++n) {
            publishing |= records[n].publish;
            h.checksum = checksum(h.checksum, &records[n].checksum, sizeof(records[n].checksum));
        }
    }
    if (!publishing) return -1;
    h.integrity = checksum(MAGIC, &h, sizeof(h) - sizeof(h.integrity));
    return nx_vmc_transfer(j->file, 0, &h, sizeof(h), 1) || fsync(j->file) ? -1 : 0;
}

int nx_vmc_journal_apply(struct nx_vmc_journal *j, int (*flush_disk)(int),
                         int (*verify_staged)(uint32_t, const char *), const char *template)
{
    struct header h;
    unsigned int i, n, count, pass, slot, b, bytes;
    uint32_t sum = MAGIC, staged = 0;
    uint64_t size;
    static const unsigned char steps[] = {NXVC_STEP_JOURNAL, NXVC_STEP_WRITE,
                                          NXVC_STEP_PUBLISH, NXVC_STEP_READBACK};
    nx_vmc_report_step(NXVC_STEP_JOURNAL);
    if (nx_vmc_transfer(j->file, 0, &h, sizeof(h), 0) || h.magic != MAGIC ||
        h.integrity != checksum(MAGIC, &h, sizeof(h) - sizeof(h.integrity)) ||
        h.start != j->start || h.sectors != j->sectors || h.fingerprint != j->fingerprint ||
        h.mode > NX_JOURNAL_DISC_SETS || !h.used || h.used > PAGES) return -1;
    size = at_record(h.used);
    if (h.mode == STAGED_PS2) {
        if (nx_vmc_transfer(j->file, size, &staged, sizeof(staged), 0) || !card_extent_valid(j, staged)) return -1;
        if (j->staged_sector && j->staged_sector != staged) return -1;
        sum = checksum(sum, &staged, sizeof(staged));
        size += sizeof(staged);
    } else if (j->staged_sector) return -1;
    if (lseek64(j->file, 0, SEEK_END) != (off64_t)size) return -1;
    memset(buckets, 0, sizeof(buckets));
    for (pass = 0; pass < 4; ++pass) {
        if (pass && (!staged || pass == 2)) nx_vmc_report_step(steps[pass]);
        for (i = 0; i < h.used;) {
            count = batch_count(i, h.used, pass);
            if (!count) { ++i; continue; }
            if (read_records(j, i, count)) return -1;
            for (n = 0; n < count; ++n, ++i) {
                struct record *entry = &records[n];
                if ((!pass && staged && card_page(staged, entry->page)) || page_io(j, entry->page, current, 0)) return -1;
                bytes = page_bytes(j, entry->page);
                if (!pass) {
                    /* Reject changed media before modifying any sector. Permit
                     * torn writes made of bytes from this transaction's two images. */
                    slot = bucket(entry->page);
                    if (buckets[slot]) return -1;
                    keys[i] = entry->page;
                    buckets[slot] = i + 1;
                    publication[i] = entry->publish;
                    for (b = 0; b < bytes; ++b)
                        if (current[b] != entry->before[b] && current[b] != entry->after[b]) return -1;
                    sum = checksum(sum, &entry->checksum, sizeof(entry->checksum));
                } else if (memcmp(current, entry->after, bytes)) {
                    if (pass == 3 || page_io(j, entry->page, entry->after, 1)) return -1;
#ifdef NX_VMC_HOST_FIXTURE
                    {
                        extern void nx_vmc_test_write(void);
                        nx_vmc_test_write();
                    }
#endif
                }
            }
        }
        if (!pass && (sum != h.checksum ||
            (staged && !j->staged_sector && verify_staged(staged, template)))) return -1;
        if ((pass == 1 || pass == 2) && flush_disk(j->disk)) return -1;
    }
    j->mode = h.mode == STAGED_PS2 ? 0 : h.mode;
    return 0;
}
