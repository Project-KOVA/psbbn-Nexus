/* SPDX-License-Identifier: MIT. Only the selected optical PS2 edition may boot. */
#include "browser.h"
#include "nexus_catalog.h"
#include <unistd.h>
#include <fcntl.h>
#include <kernel.h>
#include <libcdvd.h>
#include <string.h>
#include <stdio.h>

/* Real game SYSTEM.CNF files are small. Reject truncated input before parsing. */
static unsigned char config[65536] __attribute__((aligned(64)));

DiscError play_disc(const char *expected)
{
    if (!sceCdInit(SCECdINIT)) return DISC_UNREADABLE;
    int type = sceCdGetDiskType();
    if (type == SCECdNODISC || (type >= SCECdDETCT && type <= SCECdDETCTDVDD))
        return DISC_ABSENT;
    if (type != SCECdPS2CD && type != SCECdPS2CDDA && type != SCECdPS2DVD)
        return DISC_UNREADABLE;
    if (sceCdDiskReady(1) != SCECdComplete) return DISC_ABSENT;
    int fd = open("cdrom0:\\SYSTEM.CNF;1", O_RDONLY);
    if (fd < 0) return DISC_UNREADABLE;
    int size = lseek(fd, 0, SEEK_END);
    int count = -1;
    if (size > 0 && (unsigned)size <= sizeof(config) && lseek(fd, 0, SEEK_SET) == 0)
        count = read(fd, config, size);
    close(fd);

    struct nx_iso_info info = {0};
    if (count <= 0 || count != size || nx_parse_boot_config(config, count, &info) != NX_ISO_OK)
        return DISC_UNREADABLE;
    if (strcmp(info.game_id,expected) != 0) return DISC_DIFFERENT;

    fd = open(info.boot_path, O_RDONLY);
    if (fd < 0) return DISC_UNREADABLE;
    unsigned char header[20] __attribute__((aligned(64)));
    count = read(fd, header, sizeof(header));
    close(fd);
    if (count != sizeof(header) || memcmp(header,"\177ELF\1\1",6) ||
        header[16] != 2 || header[17] || header[18] != 8 || header[19])
        return DISC_UNREADABLE;
    LoadExecPS2(info.boot_path, 0, NULL);
}
