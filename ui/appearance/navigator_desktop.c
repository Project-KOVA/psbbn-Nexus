/* SPDX-License-Identifier: MIT */
#include <stdint.h>

enum {
    NAVIGATOR_CODE = 1516, NAVIGATOR_DATA = 25076,
    ABOUT_ENABLE_RETURN = 0x448c, ABOUT_LOAD_RETURN = 0x2f58,
    DESKTOP_MODE = 2,
};

extern int guest_call(uint32_t entry, void *amx, uintptr_t a1, uintptr_t a2, uintptr_t a3);
extern int prior_xml_load(void *amx, const int *args);
extern int prior_send(void *amx, const int *args);
extern volatile int launcher_switching, launcher_mode, launcher_id, launcher_vt;

static int at_navigator_site(const uint32_t *context, unsigned site)
{
    if (context[4] != site)
        return 0;
    const uint32_t *header = (const void *)(uintptr_t)context[0];
    return header && header[3] == NAVIGATOR_CODE && header[4] == NAVIGATOR_DATA;
}

int navigator_desktop_send(void *amx, const int *args)
{
    /* The signed script disables About if an XML load is pending. Desktop
       launches locally. The other rows keep their usual busy behavior. */
    if (args[0] == 24 && at_navigator_site(amx, ABOUT_ENABLE_RETURN)) {
        int enable[] = {24, args[1], args[2], args[3], 1, args[5], args[6]};
        return guest_call((uintptr_t)prior_send, amx, (uintptr_t)enable, 0, 0);
    }
    return guest_call((uintptr_t)prior_send, amx, (uintptr_t)args, 0, 0);
}

int navigator_desktop_load(void *amx, const int *args)
{
    if (args[0] != 16 || args[4] != 2 || !at_navigator_site(amx, ABOUT_LOAD_RETURN))
        return guest_call((uintptr_t)prior_xml_load, amx, (uintptr_t)args, 0, 0);
    if (!launcher_switching) {
        /* appPreInit opens /dev/ttyN. tty0 follows the active console. */
        launcher_vt = 0;
        launcher_id = 0;
        launcher_mode = DESKTOP_MODE;
        launcher_switching = 1;
    }
    return 0;
}

/* The stock NTSC child's execlp call has twelve more arguments on its stack.
   Tail-call its resolved libc entry with those arguments and its gp intact.
   s8 holds the stock launcher's saved mode at this exact call site. */
__asm__(
    ".text\n.set push\n.set noreorder\n"
    ".globl navigator_desktop_exec\nnavigator_desktop_exec:\n"
    "li $t0,2\n"
    "bne $s8,$t0,1f\n nop\n"
    "lui $a0,%hi(desktop_startx)\naddiu $a0,$a0,%lo(desktop_startx)\n"
    "move $a1,$a0\n"
    "1: jr $t9\n nop\n.set pop\n"
    ".section .rodata\ndesktop_startx: .asciz \"/opt0/bn/xwindow/tools/nexus-startx\"\n.previous\n"
);
