/* SPDX-License-Identifier: MIT */
/* Relink only these callbacks on the recorded Desktop and Sony engines. */
#include <stdint.h>
extern int guest_call(uint32_t, void *, uintptr_t, uintptr_t, uintptr_t);
extern int find_script(void *, unsigned, unsigned);
extern int entry_file(void *, int, const char *);
extern int *address(void *, int);
extern int previous_dom_get(void *, const int *);
enum { AMX_FRAME=5, AMX_STACK=8, AMX_STACK_TOP=9 };
static unsigned word(const unsigned char *p) { return *(const unsigned *)p; }
static unsigned next_instruction(void *amx) { return ((unsigned *)amx)[4]; }
#include "top_menu_return.inc"
#include "movie_info_size.inc"

int menu_repair_set(void *amx, const int *args)
{
    if (protected_menu_return(amx,args)) return 0;
    return guest_call(0x4f38d0,amx,(uintptr_t)args,0,0);
}

int menu_repair_get(void *amx, const int *args)
{
    int result=guest_call((uintptr_t)previous_dom_get,amx,(uintptr_t)args,0,0);
    if (result) movie_info_size(amx,args);
    return result;
}
