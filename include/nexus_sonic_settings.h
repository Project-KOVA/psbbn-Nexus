/* SPDX-License-Identifier: MIT */
#ifndef NEXUS_SONIC_SETTINGS_H
#define NEXUS_SONIC_SETTINGS_H

/* Mode 7 uses the spare Mode 4 bit in Nexus settings and tokens. Bit 7
 * already stores the PS2 Logo preference in the launch token. */
enum { NX_NEUTRINO_MODE7 = 0x10,
       NX_SONIC_DISPLAY_COUNT = 6, NX_SONIC_COMPAT_MASK = 0x2d | NX_NEUTRINO_MODE7,
       NX_OPL_DISPLAY_COUNT = 6, NX_OPL_COMPAT_MASK = 0x1f,
       NX_SONIC_SETTINGS_BYTES = 7, NX_SONIC_ARGC = 5, NX_SONIC_MAX_ARGC = 9,
       NX_RETURN_DISABLE = 0x40, NX_LOGO_DISABLE = 0x80,
       NX_LAUNCH_PREFERENCES = NX_RETURN_DISABLE | NX_LOGO_DISABLE };
#define NX_SHARED_VMC_FILE "/VMC/NEXUS64.bin"
#define NX_SHARED_VMC_SLOT2_FILE "/VMC/NEXUS64-2.bin"
#define NX_SHARED_VMC_PATH "ata0:" NX_SHARED_VMC_FILE
#define NX_SHARED_VMC_SLOT2_PATH "ata0:" NX_SHARED_VMC_SLOT2_FILE
#define NX_SHARED_VMC_BYTES (64u * 1024u * 1024u)

/* The stock HDD app route inserts this six-character argument after argv[0]. */
static inline int nx_sonic_encode(char core, unsigned display, unsigned compat,
                                 char token[NX_SONIC_SETTINGS_BYTES])
{
    static const char hex[] = "0123456789abcdef";
    int opl = core == '2' || core == '4';
    unsigned modes = opl ? NX_OPL_DISPLAY_COUNT : NX_SONIC_DISPLAY_COUNT;
    unsigned mask = opl ? NX_OPL_COMPAT_MASK : NX_SONIC_COMPAT_MASK;
    if (display >= modes || (compat & ~(mask | NX_LAUNCH_PREFERENCES))) return 0;
    token[0] = 'N';
    token[1] = 'X';
    token[2] = core;
    token[3] = '0' + display;
    token[4] = hex[compat >> 4];
    token[5] = hex[compat & 15];
    token[6] = 0;
    return 1;
}

static inline int nx_sonic_settings_encode(unsigned display, unsigned compat,
                                           char token[NX_SONIC_SETTINGS_BYTES])
{
    return nx_sonic_encode('1', display, compat, token);
}

static inline int nx_sonic_opl_settings_encode(unsigned display, unsigned compat,
                                               char token[NX_SONIC_SETTINGS_BYTES])
{
    return nx_sonic_encode('2', display, compat, token);
}

static inline int nx_sonic_hex(unsigned char digit)
{
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    return -1;
}

static inline int nx_sonic_decode(char core, const char *token, unsigned *display, unsigned *compat)
{
    int opl = core == '2' || core == '4';
    int modes = opl ? NX_OPL_DISPLAY_COUNT : NX_SONIC_DISPLAY_COUNT;
    unsigned allowed = opl ? NX_OPL_COMPAT_MASK : NX_SONIC_COMPAT_MASK;
    int high, low;
    unsigned mask;
    if (!token || token[0] != 'N' || token[1] != 'X' || token[2] != core ||
        token[3] < '0' || token[3] >= '0' + modes) return 0;
    high = nx_sonic_hex(token[4]);
    if (high < 0) return 0;
    low = nx_sonic_hex(token[5]);
    if (low < 0 || token[6]) return 0;
    mask = (unsigned)(high * 16 + low);
    if (mask & ~(allowed | NX_LAUNCH_PREFERENCES)) return 0;
    *display = token[3] - '0';
    *compat = mask & allowed;
    return 1;
}

/* Absence of a saved override enables return. Call after token validation. */
static inline int nx_sonic_return_enabled(const char *token)
{
    return !token || !(nx_sonic_hex(token[4]) & (NX_RETURN_DISABLE >> 4));
}

static inline int nx_sonic_logo_enabled(const char *token)
{
    return !token || !(nx_sonic_hex(token[4]) & (NX_LOGO_DISABLE >> 4));
}

static inline int nx_sonic_settings_decode(const char *token, unsigned *display, unsigned *compat)
{
    return nx_sonic_decode('1', token, display, compat);
}

static inline int nx_sonic_opl_settings_decode(const char *token, unsigned *display, unsigned *compat)
{
    return nx_sonic_decode('2', token, display, compat);
}

struct nx_sonic_settings_args {
    char *argv[NX_SONIC_MAX_ARGC + 1];
    char gsm[13];
    char gc[10];
};

int nx_sonic_settings_args(int argc, char *const argv[], struct nx_sonic_settings_args *out);
#endif
