/* SPDX-License-Identifier: MIT */
#ifndef NETLINK_ACTIVITY_H
#define NETLINK_ACTIVITY_H
typedef struct { int players; char time[25]; } PlayerReport;
int activity_parse(const char *response, PlayerReport *out);
int activity_request(const char *host,int port,PlayerReport *out);
void activity_start(const char *address);
int activity_poll(PlayerReport *out);
void activity_yield(void);
void browser_report(const PlayerReport *report);
#endif
