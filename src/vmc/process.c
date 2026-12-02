/* SPDX-License-Identifier: MIT. AF_UNIX streams carry the worker pipe protocol.
 * MSG_NOSIGNAL protects only this send; the dashboard's SIGPIPE state is intact.
 */
#define _GNU_SOURCE 1
#include "nexus_vmc_process.h"
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <string.h>

extern char **environ;
static int receive(void *context,void *out,unsigned int bytes) {
    nxvp_process *p=(nxvp_process *)context;ssize_t n;
    if(p->receive_fd<0)return -1;
    n=recv(p->receive_fd,out,bytes,0);
    if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR))return NXVC_AGAIN;
    return (int)n;
}
static int transmit(void *context,const void *data,unsigned int bytes) {
    nxvp_process *p=(nxvp_process *)context;ssize_t n;
    if(p->command_fd<0)return -1;
    n=send(p->command_fd,data,bytes,MSG_NOSIGNAL);
    if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR))return NXVC_AGAIN;
    return (int)n;
}
static int poll_exit(void *context,int *status) {
    nxvp_process *p=(nxvp_process *)context;int raw=0,r;
    if(p->reaped || p->never_started){*status=p->exit_status;return 1;}
    r=(int)waitpid((pid_t)p->pid,&raw,WNOHANG);
    if(r==0 || (r<0 && errno==EINTR))return 0;
    if(r!=p->pid || r<0){if(r<0 && errno==ECHILD)p->lost_child=1;return -1;}
    p->reaped=1;++p->reap_successes;
    p->exit_status=WIFEXITED(raw)?WEXITSTATUS(raw):WIFSIGNALED(raw)?128+WTERMSIG(raw):255;
    *status=p->exit_status;return 1;
}
static void stop(void *context) {
    nxvp_process *p=(nxvp_process *)context;
    if(p->stopped)return;
    p->stopped=1;++p->stop_requests;
    if(p->pid>0 && !p->reaped && !p->lost_child)kill((pid_t)p->pid,SIGTERM);
    if(p->command_fd>=0)shutdown(p->command_fd,SHUT_WR);
    if(p->receive_fd>=0)shutdown(p->receive_fd,SHUT_RD);
}
static void final_close(void *context) {
    nxvp_process *p=(nxvp_process *)context;
    if(!p->reaped && !p->never_started)return;
    if(p->command_fd>=0)close(p->command_fd);
    if(p->receive_fd>=0)close(p->receive_fd);
    p->command_fd=p->receive_fd=-1;p->pid=0;++p->final_closes;
}
void nxvp_init(nxvp_process *p) {
    if(!p)return;
    memset(p,0,sizeof(*p));p->receive_fd=p->command_fd=-1;
}
static void decimal(nxv_u64 n,char *out) {
    char reverse[20];unsigned int used=0,i;
    do{reverse[used++]=(char)('0'+n%10);n/=10;}while(n);
    for(i=0;i<used;i++)out[i]=reverse[used-i-1];
    out[used]=0;
}
static int absolute(const char *s) {
    unsigned int n;if(!s || s[0]!='/')return 0;
    for(n=0;n<1024 && s[n];n++)if((unsigned char)s[n]<32)return 0;
    return n>1 && n<1024;
}
static int prepare(int *fd) {
    int next,flags;
    if(*fd<3){next=fcntl(*fd,F_DUPFD,3);close(*fd);*fd=next;if(next<0)return -1;}
    flags=fcntl(*fd,F_GETFD);
    return flags<0 || fcntl(*fd,F_SETFD,flags|FD_CLOEXEC)<0?-1:0;
}
static void close_pairs(int *a,int *b) {
    unsigned int i;for(i=0;i<2;i++){if(a[i]>=0)close(a[i]);if(b[i]>=0)close(b[i]);}
}
int nxvp_start(nxvp_process *p,nxvc_client *client,const char *helper,const char *backing,
               nxv_u64 offset,nxv_u64 length,const char *card,nxv_u64 tag) {
    int command[2]={-1,-1},response[2]={-1,-1},r,flags;unsigned int i,n;pid_t pid;
    struct rlimit limit;char off[21],len[21],session[21];char *argv[7];nxvc_io io;
    struct sigaction defaults,child_disposition;sigset_t empty;
    if(!p || !client || !absolute(helper) || !absolute(backing) || !card || !length || offset>~(nxv_u64)0-length)return NXV_ARGUMENT;
    for(n=0;n<255 && card[n];n++)if((unsigned char)card[n]<32 || card[n]=='/' || card[n]=='\\')return NXV_ARGUMENT;
    if(!n || n==255)return NXV_ARGUMENT;
    if(p->pid || p->receive_fd>=0 || p->command_fd>=0)return NXV_LIMIT;
    r=nxvc_available(client,tag);if(r!=NXV_OK)return r;
    if(sigaction(SIGCHLD,0,&child_disposition) || child_disposition.sa_handler!=SIG_DFL ||
       (child_disposition.sa_flags&SA_NOCLDWAIT))return NXV_UNSUPPORTED;
    if(getrlimit(RLIMIT_NOFILE,&limit) || limit.rlim_cur==RLIM_INFINITY || limit.rlim_cur>65536)return NXV_LIMIT;
    decimal(offset,off);decimal(length,len);decimal(tag,session);
    argv[0]=(char *)helper;argv[1]=(char *)backing;argv[2]=off;argv[3]=len;argv[4]=(char *)card;argv[5]=session;argv[6]=0;
    memset(&defaults,0,sizeof(defaults));defaults.sa_handler=SIG_DFL;sigemptyset(&defaults.sa_mask);sigemptyset(&empty);
    p->stopped=0;p->reaped=0;p->never_started=1;p->lost_child=0;p->exit_status=127;
    io.context=p;io.read=receive;io.write=transmit;io.reap=poll_exit;io.stop=stop;io.close=final_close;
    r=nxvc_open(client,&io,tag);if(r!=NXV_MORE)return r;
    if(socketpair(AF_UNIX,SOCK_STREAM,0,command) || socketpair(AF_UNIX,SOCK_STREAM,0,response))goto failed;
    for(i=0;i<2;i++)if(prepare(&command[i]) || prepare(&response[i]))goto failed;
    flags=fcntl(command[0],F_GETFL);if(flags<0 || fcntl(command[0],F_SETFL,flags|O_NONBLOCK)<0)goto failed;
    flags=fcntl(response[0],F_GETFL);if(flags<0 || fcntl(response[0],F_SETFL,flags|O_NONBLOCK)<0)goto failed;
    pid=fork();if(pid<0)goto failed;
    if(!pid) {
        int fd;
        if(sigaction(SIGTERM,&defaults,0) || sigaction(SIGINT,&defaults,0) ||
           sigaction(SIGIO,&defaults,0) || sigaction(SIGPIPE,&defaults,0) ||
           sigprocmask(SIG_SETMASK,&empty,0))_exit(127);
        if(dup2(command[1],STDIN_FILENO)<0 || dup2(response[1],STDOUT_FILENO)<0)_exit(127);
        for(fd=3;fd<(int)limit.rlim_cur;fd++)close(fd);
        execve(helper,argv,environ);_exit(127);
    }
    close(command[1]);close(response[1]);p->command_fd=command[0];p->receive_fd=response[0];
    p->pid=(int)pid;p->never_started=0;return NXV_MORE;
failed:
    close_pairs(command,response);nxvc_retire(client,tag);return NXV_MORE;
}
