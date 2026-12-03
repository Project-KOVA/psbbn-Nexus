/* SPDX-License-Identifier: MIT */
#include "activity.h"
#ifdef _EE
/* Keep all descriptors in PS2IP's socket table, including select and ioctl. */
#define socket lwip_socket
#define connect lwip_connect
#define getsockopt lwip_getsockopt
#define send lwip_send
#define recv lwip_recv
#define select lwip_select
#define close lwip_close
#define ioctl lwip_ioctl
extern int lwip_ioctl(int fd,long command,void *value);
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#ifdef _EE
#include <timer.h>
static long long milliseconds(void) { return GetTimerSystemTime()/(kBUSCLK/1000); }
#else
#include <time.h>
static long long milliseconds(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (long long)now.tv_sec*1000+now.tv_nsec/1000000;
}
#endif

static int ready(int fd,int writing,long long deadline)
{
    long long ms=deadline-milliseconds();
    if (ms<=0) return 0;
    struct timeval timeout={ms/1000,(ms%1000)*1000};
    fd_set set;
    FD_ZERO(&set);
    FD_SET(fd,&set);
    return select(fd+1,writing ? NULL : &set,writing ? &set : NULL,NULL,&timeout)>0;
}

int activity_request(const char *host,int port,PlayerReport *out)
{
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;
    addr.sin_port=htons(port);
    if (!inet_aton(host,&addr.sin_addr)) return 0;
    int fd=socket(AF_INET,SOCK_STREAM,0);
    if (fd<0) { printf("NetLink socket error %d\n",errno); return 0; }
    int ok=0, error=0;
    socklen_t error_size=sizeof(error);
    long long deadline=milliseconds()+5000;
    char buf[1536];
    const char *stage="nonblocking mode";
    int on=1;
    if (ioctl(fd,FIONBIO,&on)<0) goto done;
    stage="connect";
    if (connect(fd,(struct sockaddr *)&addr,sizeof(addr))<0 &&
        (!ready(fd,1,deadline) ||
         getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&error_size)<0 || error)) goto done;
    int remaining=snprintf(buf,sizeof(buf),"GET /v1/servers?provider=sandstorm&disc_id=SLUS_207.44&format=ps2 HTTP/1.0\r\nHost: %s:%d\r\nConnection: close\r\n\r\n",host,port);
    stage="send";
    for (int sent=0;sent<remaining;) {
        if (!ready(fd,1,deadline)) goto done;
        int n=send(fd,buf+sent,remaining-sent,0);
        if (n<=0) goto done;
        sent+=n;
    }
    size_t used=0;
    stage="response";
    while (used<sizeof(buf)-1 && ready(fd,0,deadline)) {
        int n=recv(fd,buf+used,sizeof(buf)-1-used,0);
        if (n<0 || (n>0 && memchr(buf+used,0,n))) break;
        if (n==0) {
            buf[used]=0;
            ok=activity_parse(buf,out);
            break;
        }
        used+=n;
    }
done:
    if (!ok) printf("NetLink %s failed (errno %d, socket %d)\n",stage,errno,error);
    close(fd);
    return ok;
}
