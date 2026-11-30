/* SPDX-License-Identifier: MIT
 * Disc-sector checksum values from OPL's CheckPS2Logo, pinned at
 * c533f939195847df1cd4d905f089aeb07300c72e (AFL-3.0).
 */
static int nx_logo_read(int fd, unsigned char *data, size_t size)
{
    while (size) {
        int count = read(fd, data, size);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return 0;
        data += count;
        size -= count;
    }
    return 1;
}

static int nx_ps2_logo_available(int iso)
{
    unsigned char rom[5];
    int fd = open("rom0:ROMVER", O_RDONLY);
    if (fd < 0) return 0;
    int known = nx_logo_read(fd, rom, sizeof(rom));
    close(fd);
    if (!known || !rom[4] || !strchr("EJACH", rom[4])) return 0;
    fd = open("rom0:PS2LOGO", O_RDONLY);
    if (fd < 0) return 0;
    close(fd);

    int64_t original = lseek64(iso, 0, SEEK_CUR);
    if (original < 0 || lseek64(iso, 0, SEEK_SET) != 0) return 0;
    unsigned char sector[2048];
    unsigned checksum = 0, key = 0;
    int valid = 1;
    for (int i = 0; i < 12 && valid; ++i) {
        valid = nx_logo_read(iso, sector, sizeof(sector));
        if (!valid) break;
        if (!i) key = sector[0];
        if (!key) { valid = 0; break; }
        for (unsigned j = 0; j < sizeof(sector); ++j) {
            unsigned decoded = sector[j] ^ key;
            checksum += ((decoded << 3) | (decoded >> 5)) & 255;
        }
    }
    return lseek64(iso, original, SEEK_SET) == original && valid &&
           checksum == (rom[4] == 'E' ? 0x1555ab : 0x120519);
}
