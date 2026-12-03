/* SPDX-License-Identifier: MIT */
typedef __UINTPTR_TYPE__ address;
extern int guest_call(unsigned target, void *amx, address a, address b, address c);
extern unsigned menu_syscall(unsigned, unsigned, address, unsigned);

struct startup_wait {
    void *owner;
    int next_poll;
};
extern struct startup_wait nx_startup_wait;

int nx_top_sound_info(unsigned *amx, const int *args)
{
    int result = guest_call(0x516460, amx, (address)args, 0, 0);
    struct startup_wait *wait = &nx_startup_wait;
    if (wait->next_poll < 0 || amx[4] != 0xd1c || args[0] != 12 ||
        args[1] != 5 || args[3] != 256) return result;

    const unsigned *header = (const unsigned *)(address)amx[0];
    unsigned frame = amx[5];
    if (header[3] != 1132 || header[4] != 10260 || header[5] != 11176 ||
        header[6] != 16296 || header[7] != 3148 || frame < 1044 ||
        frame > amx[9] || (frame & 3) || amx[8] != frame - 1044 ||
        (unsigned)args[2] != frame - 1024) return result;

    /* The signed script pushes four argument cells immediately below its
       iteration counter. The first status cell immediately follows it. */
    int *counter = 0;
    if (guest_call(0x78b530, amx, frame - 1028, (address)&counter, 0) ||
        !counter || counter != args + 4) return result;
    if (!wait->owner && *counter == 0) wait->owner = amx;
    if (wait->owner != amx) return result;
    if (wait->next_poll != *counter || counter[1] != -1) {
        wait->next_poll = -1;
    } else if (++wait->next_poll == 8) {
        static const char message[] = "NXMENU startup MIDI status unavailable at poll 8\n";
        *counter = 600; /* The script increments and takes its normal timeout exit. */
        wait->next_poll = -1;
        menu_syscall(4004, 2, (address)message, sizeof(message)-1);
    }
    return result;
}
