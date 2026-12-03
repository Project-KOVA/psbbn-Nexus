/* SPDX-License-Identifier: MIT. Module order and DHCP setup follow PS2SDK's
 * tcpip-dhcp sample (ps2dev, Academic Free License 2.0). */
#include "activity.h"
#include <kernel.h>
#include <loadfile.h>
#include <iopheap.h>
#include <sbv_patches.h>
#include <netman.h>
#include <ps2ip.h>
#include <stdio.h>
#include <string.h>

extern unsigned char dev9_irx[],netman_irx[],smap_irx[];
extern unsigned int size_dev9_irx,size_netman_irx,size_smap_irx;
static unsigned char stack[32768] __attribute__((aligned(16)));
static char host[16];
static int lock=-1, pending;
static PlayerReport received;

static void wake_thread(int alarm,unsigned short ticks,void *arg)
{
    (void)alarm; (void)ticks;
    iWakeupThread(*(int *)arg);
}

static void wait_ticks(unsigned short ticks)
{
    int id=GetThreadId();
    if (SetAlarm(ticks,wake_thread,&id)>=0) SleepThread();
}

void activity_yield(void)
{
    if (lock>=0) wait_ticks(16);
}

static int module(void *data,int size)
{
    int result=-1;
    return SifExecModuleBuffer(data,size,0,NULL,&result)>=0 && result>=0;
}

static void fetch_reports(void *arg)
{
    (void)arg;
    printf("NetLink initializing Ethernet\n");
    SifLoadFileInit();
    SifInitIopHeap();
    if (sbv_patch_enable_lmb()<0 || !module(dev9_irx,size_dev9_irx) ||
        !module(netman_irx,size_netman_irx) || !module(smap_irx,size_smap_irx) ||
        NetManInit()<0) { printf("NetLink Ethernet unavailable\n"); ExitThread(); return; }
    struct ip4_addr zero={0};
    t_ip_info info;
    if (ps2ipInit(&zero,&zero,&zero)<0 || ps2ip_getconfig("sm0",&info)<0) { ExitThread(); return; }
    info.dhcp_enabled=1;
    if (ps2ip_setconfig(&info)<0) { ExitThread(); return; }
    printf("NetLink Ethernet waiting for DHCP\n");
    unsigned last_state=~0u;
    for (;;) {
        PlayerReport report;
        int status=ps2ip_getconfig("sm0",&info);
        if (status>=0 && info.dhcp_status!=last_state) {
            last_state=info.dhcp_status;
            printf("NetLink DHCP state %u\n",last_state);
        }
        if (status<0 || info.dhcp_status!=DHCP_STATE_BOUND) {
            wait_ticks(16000);
            continue;
        }
        if (activity_request(host,8787,&report)) {
            WaitSema(lock);
            received=report;
            pending=1;
            SignalSema(lock);
            printf("NetLink report SLUS_207.44 %d %s\n",report.players,report.time);
            for (int sec=0;sec<60;++sec) wait_ticks(16000);
        } else {
            printf("NetLink refresh unavailable; keeping last observation\n");
            for (int sec=0;sec<30;++sec) wait_ticks(16000);
        }
    }
}

void activity_start(const char *address)
{
    if (!address || !*address || strlen(address)>=sizeof(host)) return;
    strcpy(host,address);
    ee_sema_t sem={.max_count=1,.init_count=1};
    lock=CreateSema(&sem);
    if (lock<0) { printf("NetLink semaphore error %d\n",lock); return; }
    ee_thread_status_t main_status;
    int status=ReferThreadStatus(GetThreadId(),&main_status);
    if (status<0) { printf("NetLink thread status error %d\n",status); return; }
    /* The renderer polls vsync. Give the sleeping I/O thread a chance to run
     * even while the main thread is continuously runnable. */
    ee_thread_t worker={.func=fetch_reports,.stack=stack,.stack_size=sizeof(stack),
                        .gp_reg=&_gp,.initial_priority=main_status.current_priority>1 ?
                            main_status.current_priority-1 : 1};
    int id=CreateThread(&worker);
    int started=id<0 ? id : StartThread(id,NULL);
    printf("NetLink Ethernet thread %d start %d priority %d\n",id,started,worker.initial_priority);
}

int activity_poll(PlayerReport *out)
{
    if (lock<0 || PollSema(lock)<0) return 0;
    int updated=pending;
    if (updated) { *out=received; pending=0; }
    SignalSema(lock);
    return updated;
}
