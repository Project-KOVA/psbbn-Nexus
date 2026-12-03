/* SPDX-License-Identifier: MIT */
typedef unsigned int word;
struct counters { word calls, idle; };

#ifdef NX_V14_SOUND_WAIT
extern word menu_syscall(word number, word a, word b, word c);
#define call menu_syscall
#else
/* Retained for reproducing v13. Its logger underdeclared syscall clobbers. */
static word call(word number, word a, word b, word c)
{
    register word v0 __asm__("$2") = number;
    register word a0 __asm__("$4") = a, a1 __asm__("$5") = b, a2 __asm__("$6") = c;
    __asm__ volatile("syscall" : "+r"(v0) : "r"(a0),"r"(a1),"r"(a2) : "$7","memory");
    return v0;
}
#endif

void nx_menu_tick(int sound_result)
{
    struct counters *s = (struct counters *)0xbc0230;
    word count = ++s->calls;
    int first_idle = !sound_result && !s->idle;
    if (first_idle) s->idle = 1;
    if (count != 1 && count != 60 && count != 300 && count != 600 && !first_idle
#ifdef NX_V14_SOUND_WAIT
        && count != 8
#endif
    ) return;
    char line[34];
    for (unsigned i=0; i<7; i++) line[i] = "NXMENU "[i];
    line[15] = line[24] = ' ';
    line[33] = '\n';
    word values[] = {call(4043,0,0,0), count, (word)sound_result};
    for (unsigned i=0; i<3; i++) {
        for (unsigned j=0; j<8; j++) {
            unsigned n = (values[i] >> (28-4*j)) & 15;
            line[7+9*i+j] = n < 10 ? '0'+n : 'a'+n-10;
        }
    }
    call(4004,2,(word)line,sizeof(line));
}
