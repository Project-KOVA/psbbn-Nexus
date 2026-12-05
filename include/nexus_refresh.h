/* SPDX-License-Identifier: MIT. Private, per-run worker-to-dashboard pipe. */
#ifndef NEXUS_REFRESH_H
#define NEXUS_REFRESH_H
enum nx_refresh_kind {
    NX_REFRESH_PROGRESS = 1, NX_REFRESH_PS2, NX_REFRESH_USB, NX_REFRESH_PS1,
    NX_REFRESH_MUSIC, NX_REFRESH_BUSY, NX_REFRESH_ART_FAILED, NX_REFRESH_USB_DISABLED,
    NX_REFRESH_MOVIES, NX_REFRESH_MOVIES_UPDATED
};
struct nx_refresh_event { unsigned kind, first, second, third; };
#ifdef NX_REFRESH_WORKER
#include <errno.h>
#include <unistd.h>
static int refresh_ui;
static void refresh_event(unsigned kind, unsigned first, unsigned second, unsigned third)
{
    struct nx_refresh_event event;
    if (!refresh_ui) return;
    event.kind=kind; event.first=first; event.second=second; event.third=third;
    /* One record fits in PIPE_BUF and has just one producer at a time. */
    while (write(STDOUT_FILENO,&event,sizeof(event))<0 && errno==EINTR) {}
}
#endif
#endif
