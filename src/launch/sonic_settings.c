/* SPDX-License-Identifier: MIT */
#include "nexus_sonic_settings.h"

#include <string.h>

int nx_sonic_settings_args(int argc, char *const argv[], struct nx_sonic_settings_args *out)
{
    static const char *const modes[NX_SONIC_DISPLAY_COUNT] = {
        "", "-gsm=fp1", "-gsm=fp2", "-gsm=1080ix1", "-gsm=1080ix2", "-gsm=1080ix3"
    };
    unsigned display = 0, compatibility = 0;
    int extra = argc == NX_SONIC_ARGC + 1;
    if (!argv || !out || (!extra && argc != NX_SONIC_ARGC)) return 0;
    if (extra && !nx_sonic_settings_decode(argv[1], &display, &compatibility)) return 0;
    out->argv[0] = argv[0];
    for (int i = 1; i < NX_SONIC_ARGC; ++i) out->argv[i] = argv[i + extra];
    int count = NX_SONIC_ARGC;
    if (display) {
        strcpy(out->gsm, modes[display]);
        out->argv[count++] = out->gsm;
    }
    if (compatibility) {
        strcpy(out->gc, "-gc=");
        char *mode = out->gc + 4;
        unsigned numbered = compatibility & ~NX_NEUTRINO_MODE7;
        for (unsigned bit = 0; bit <= 5; ++bit)
            if (numbered & (1u << bit)) *mode++ = '0' + bit;
        if (compatibility & NX_NEUTRINO_MODE7) *mode++ = '7';
        *mode = 0;
        out->argv[count++] = out->gc;
    }
    if (!extra || nx_sonic_return_enabled(argv[1])) out->argv[count++] = "-igr=nexus";
    if (!extra || nx_sonic_logo_enabled(argv[1])) out->argv[count++] = "-logo";
    out->argv[count] = NULL;
    return count;
}
