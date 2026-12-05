/* SPDX-License-Identifier: MIT */
static int protected_menu_return(void *amx, const int *args)
{
    unsigned pc = next_instruction(amx);
    if (args[0] == 12 && ((pc == 0x23f0 && args[2] == 304) ||
                         (pc == 0x2420 && args[2] == 316)) && find_script(amx, 2644, 64976)) {
        const unsigned char *context = amx;
        unsigned frame = word(context + AMX_FRAME*4), top = word(context + AMX_STACK_TOP*4);
        if (!(frame & 3) && frame >= word(context + AMX_STACK*4) && frame <= top && top-frame >= 24) {
            int *call = address(amx, frame);
            if (call && call[1] == 0xde6c) {
                static const char *const returns[][2] = {
                    {"NEXUS-LOGO-PICKER", "NEXUS-CUSTOMIZE"},
                    {"NEXUS-DEFAULT-LOADER", "GROUP-UTILITY"},
                    {"NEXUS-CARD-DEFAULT", "NEXUS-DEFAULT-LOADER"},
                    {"NEXUS-PS1-CARD-DEFAULT", "NEXUS-DEFAULT-LOADER"},
                    {"NEXUS-PS2LOGO-DEFAULT", "NEXUS-DEFAULT-LOADER"},
                    {"NEXUS-APP-STATUS-OPL", "NEXUS-CHANNEL-APPS"},
                    {"NEXUS-APP-STATUS-WLE", "NEXUS-CHANNEL-APPS"},
                    {"NEXUS-APP-STATUS-SMS", "NEXUS-CHANNEL-APPS"},
                };
                /* These links go up one level. The signed forward-link helper
                 * would give the parent a Back link to its own child. */
                for (unsigned i = 0; i < sizeof(returns)/sizeof(returns[0]); ++i)
                    if (entry_file(amx, call[4], returns[i][0]) && entry_file(amx, call[3], returns[i][1]))
                        return 1;
            }
        }
    }
    return 0;
}
