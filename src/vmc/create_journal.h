/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_VMC_CREATE_JOURNAL_H
#define NEXUS_VMC_CREATE_JOURNAL_H
#include <stdint.h>
#define NX_JOURNAL_DISC_SETS 3u

/* The raw device and journal both belong to the caller. The optional staged
 * card occupies free sectors and has been flushed and verified by this job. */
struct nx_vmc_journal {
    int disk, file;
    uint32_t start, sectors, fingerprint, mode, used, publish, staged_sector;
};

int nx_vmc_transfer(int, uint64_t, void *, unsigned int, int);
int nx_vmc_journal_init(struct nx_vmc_journal *);
int nx_vmc_journal_read(struct nx_vmc_journal *, uint32_t, unsigned int, void *);
int nx_vmc_journal_write(struct nx_vmc_journal *, uint32_t, unsigned int, const void *);
int nx_vmc_journal_can_stage(const struct nx_vmc_journal *, uint32_t);
int nx_vmc_journal_seal(struct nx_vmc_journal *);
int nx_vmc_journal_apply(struct nx_vmc_journal *, int (*flush_disk)(int),
                         int (*verify_staged)(uint32_t, const char *), const char *template);
void nx_vmc_report_step(unsigned char);
#endif
