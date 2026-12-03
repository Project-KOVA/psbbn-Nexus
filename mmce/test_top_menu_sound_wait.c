/* SPDX-License-Identifier: MIT
 * Build on a Linux host with -fno-pie -no-pie so the AMX header fits in a cell.
 */
#include <assert.h>
#include <string.h>
#include "top_menu_sound_wait.c"

struct startup_wait nx_startup_wait;
static unsigned header[] = {0, 0, 0, 1132, 10260, 11176, 16296, 3148};
static unsigned vm[10];
static int stack[262], status, events, forwards, fail_address;

int guest_call(unsigned target, void *amx, address a, address b, address c)
{
    assert(amx == vm && !c);
    if (target == 0x516460) {
        assert(a == (address)stack && !b);
        stack[5] = status;
        ++forwards;
        return 19; /* A forwarding canary. */
    }
    assert(target == 0x78b530 && a == vm[5]-1028);
    *(int **)b = stack+4;
    return fail_address;
}

unsigned menu_syscall(unsigned op, unsigned fd, address msg, unsigned size)
{
    assert(op == 4004 && fd == 2 && size == strlen((const char *)msg));
    ++events;
    return size;
}

static void reset(void)
{
    assert((address)header <= 0xffffffffU);
    memset(&nx_startup_wait, 0, sizeof(nx_startup_wait));
    vm[0] = (unsigned)(address)header;
    vm[4] = 0xd1c;
    vm[5] = 5900;
    vm[8] = vm[5]-1044;
    vm[9] = 6032;
    stack[0] = 12;
    stack[1] = 5;
    stack[2] = vm[5]-1024;
    stack[3] = 256;
    events = forwards = fail_address = 0;
}

/* Mirror the shipped script's loop and its frame-yield counter increment. */
static int run_loop(int first, int changed_at, int later)
{
    int polls = 0;
    stack[5] = 1;
    for (stack[4] = 0; stack[4] <= 600 && stack[5]; ++stack[4]) {
        status = polls < changed_at ? first : later;
        assert(nx_top_sound_info(vm, stack) == 19 && stack[5] == status);
        ++polls;
    }
    return polls;
}

int main(void)
{
    reset();
    assert(run_loop(-1, 601, -1) == 8 && events == 1 && forwards == 8);
    assert(run_loop(-1, 601, -1) == 601 && events == 1);
    reset();
    assert(run_loop(-1, 7, 0) == 8 && !events);
    reset();
    assert(run_loop(0xc00, 601, 0) == 601 && !events);
    reset();
    assert(run_loop(0, 1, -1) == 1 && !events);
    reset();
    assert(run_loop(1, 1, -1) == 601 && !events);
    reset();
    assert(run_loop(-1, 3, 2) == 601 && !events);
    reset();
    vm[4] += 4;
    assert(run_loop(-1, 601, -1) == 601 && !events);
    reset();
    header[7]++;
    assert(run_loop(-1, 601, -1) == 601 && !events);
    header[7]--;
    reset();
    stack[2] -= 4;
    assert(run_loop(-1, 601, -1) == 601 && !events);
    reset();
    vm[8] -= 4;
    assert(run_loop(-1, 601, -1) == 601 && !events);
    reset();
    fail_address = 1;
    assert(run_loop(-1, 601, -1) == 601 && !events);
    return 0;
}
