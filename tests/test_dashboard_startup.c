/* SPDX-License-Identifier: MIT */
#define NX_STARTUP_TEST 1
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "../src/dashboard_startup.c"

static int enabled, reads, answers[2], init_calls, pad_calls, help, fail_io, pressed_value;
static unsigned char *memory;
static char output[2048];
static unsigned output_used;

unsigned nx_startup_test_word(const void *p)
{
    if ((uintptr_t)p == 0x100d37c4) return 0x1234;
    if ((uintptr_t)p == 0x100db29c) return help;
    return *(const uint32_t *)p;
}

int nx_startup_call(uintptr_t entry, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
    (void)a; (void)b; (void)d;
    if (entry == (uintptr_t)nx_keyboard_init) { nx_keyboard_init(); return 0; }
    if (entry == 0x1234) return enabled;
    if (entry == 0x48fc70) { assert(a == 1); assert(reads < 2); return answers[reads++]; }
    if (entry == 0x484430) return (int)(uintptr_t)(memory + 256);
    assert(entry == 0x78b530);
    *(int **)c = &pressed_value;
    return 0;
}

int nx_startup_syscall(int call, uintptr_t a, uintptr_t b, uintptr_t c)
{
    if (fail_io) return -5;
    if (call == 4005) return 7;
    if (call == 4003) { memcpy((void *)b, "9.25 3.00\n", 10); return 10; }
    if (call == 4006) return 0;
    assert(call == 4004 && a == 2 && output_used+c < sizeof(output));
    memcpy(output+output_used, (void *)b, c);
    output_used += c; output[output_used] = 0;
    return (int)c;
}

void nx_keyboard_init(void) { ++init_calls; }
int nx_original_pad(void *amx, const int *params)
{
    assert(amx == memory && params[0] == 20);
    ++pad_calls;
    return 37;
}

static void put(unsigned at, unsigned value) { *(uint32_t *)(memory+at) = value; }
static void reset(void)
{
    settings_read=settings_result=tracing=menu_polled=dpad_returned=0;
    enabled=reads=init_calls=pad_calls=fail_io=pressed_value=0;
    answers[0]=answers[1]=0; help=1; output_used=0; output[0]=0;
    memset(memory,0,4096);
    put(0,(unsigned)(uintptr_t)(memory+128)); put(16,0x7ef4);
    put(128+12,2644); put(128+16,64976);
    put(256+24,1); put(256+12,(unsigned)(uintptr_t)(memory+512));
    strcpy((char *)memory+512,"file:/opt0/bn/script/top.xml");
}

int main(void)
{
    int params[] = {20,0,4,8,12,-1};
    memory=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    assert(memory != MAP_FAILED);
    reset();
    assert(nx_first_settings(1)==0 && nx_next_settings(1)==0 && reads==1);
    nx_finish_keyboard(); assert(init_calls==1 && !output_used);
    reset(); answers[0]=-5;
    assert(nx_first_settings(1)==-5 && nx_next_settings(1)==0 && reads==2);
    reset(); answers[0]=-5; answers[1]=-6;
    assert(nx_first_settings(1)==-5 && nx_next_settings(1)==-6 && reads==2);
    reset(); assert(nx_next_settings(1)==0 && reads==1);
    reset(); enabled=1; nx_first_settings(1); nx_finish_keyboard();
    assert(strstr(output,"nexus-boot 9.25 settings_ready\n"));
    assert(strstr(output,"nexus-boot 9.25 keyboard_ready\n"));
    put(256+88,1); assert(nx_timed_pad(memory,params)==37 && !menu_polled);
    put(256+88,0); help=0; nx_timed_pad(memory,params); assert(!menu_polled);
    help=1; put(128+12,0); nx_timed_pad(memory,params); assert(!menu_polled);
    put(128+12,2644); strcpy((char *)memory+512,"file:/opt0/bn/script/utility/sysconf.xml");
    nx_timed_pad(memory,params); assert(!menu_polled);
    strcpy((char *)memory+512,"file:/opt0/bn/script/top.xml");
    assert(nx_timed_pad(memory,params)==37 && menu_polled && !dpad_returned);
    assert(strstr(output,"top_input_poll\n"));
    pressed_value=0x2000; nx_timed_pad(memory,params); assert(!dpad_returned);
    pressed_value=0x10; assert(nx_timed_pad(memory,params)==37 && dpad_returned);
    assert(strstr(output,"top_dpad_returned\n"));
    unsigned saved=output_used;
    nx_timed_pad(memory,params); assert(output_used==saved);
    reset(); pressed_value=0x40; assert(nx_timed_pad(memory,params)==37 && !menu_polled && pad_calls==1);
    reset(); enabled=1; fail_io=1;
    assert(nx_first_settings(1)==0 && nx_next_settings(1)==0 && reads==1);
    assert(nx_timed_pad(memory,params)==37 && pad_calls==1 && !output_used);
    munmap(memory,4096);
    puts("Startup success/retry, keyboard, optional timing, exact Top Menu scope and input passthrough passed.");
    return 0;
}
