/* SPDX-License-Identifier: MIT. Writes only new private disposable cache files. */
#define _GNU_SOURCE 1
#include "nexus_vmc_cache.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
static unsigned char blob[NXVK_BLOB_MAX];
static nxv_u32 u32(const unsigned char *p){return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);}
static void put(unsigned char *p,nxv_u32 n){unsigned int i;for(i=0;i<4;++i)p[i]=(unsigned char)(n>>(i*8));}
static int exact(int fd,void *data,nxv_u32 bytes,int writing){unsigned char *p=data;while(bytes){ssize_t n=writing?write(fd,p,bytes):read(fd,p,bytes);if(n<0 && errno==EINTR)continue;if(n<=0)return -1;p+=n;bytes-=(nxv_u32)n;}return 0;}
static int ack(nxv_u32 op,nxv_u32 serial,nxv_u32 slot,nxv_u64 tag){unsigned char b[32];memset(b,0,32);put(b,0x4b41584eu);put(b+4,1);put(b+8,op);put(b+12,serial);put(b+16,slot);put(b+24,(nxv_u32)tag);put(b+28,(nxv_u32)(tag>>32));return exact(1,b,32,1);}
static int number(const char *s,nxv_u64 *n){*n=0;if(!*s)return -1;while(*s){unsigned int d=(unsigned int)(unsigned char)*s++-'0';if(d>9 || *n>(~(nxv_u64)0-d)/10)return -1;*n=*n*10+d;}return *n?0:-1;}
static int safe_base(const char *s){struct stat st;unsigned int i;if(!s || s[0]!='/' || strlen(s)>=768)return 0;for(i=0;s[i];++i)if((unsigned char)s[i]<32)return 0;return !lstat(s,&st) && S_ISDIR(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0022);}
int main(int argc,char **argv){
    char directory[832],path[856];unsigned char command[32];unsigned int i;nxv_u64 tag;nxv_u32 previous=0;int live[NXVK_SLOTS];
    if(argc!=3 || number(argv[2],&tag) || !safe_base(argv[1]))return 2;
    /* Unique path; never reuse an existing directory or a stock ictmp file. */
    if(snprintf(directory,sizeof(directory),"%s/nxv-%016llx-%u",argv[1],tag,(unsigned int)getpid())<0)return 2;
    if(mkdir(directory,0700))return 2;
    memset(live,0,sizeof(live));if(ack(0,0,0,tag))return 2;
    for(;;){
        nxv_u32 op,serial,index,length;int fd;
        if(exact(0,command,32,0))return 2;
        op=u32(command+8);serial=u32(command+12);index=u32(command+16);length=u32(command+20);
        if(u32(command)!=0x4b43584eu || u32(command+4)!=1 || !serial || serial<=previous || index>=NXVK_SLOTS || u32(command+24)!=(nxv_u32)tag || u32(command+28)!=(nxv_u32)(tag>>32))return 2;
        previous=serial;
        if(snprintf(path,sizeof(path),"%s/ictmp%04u",directory,index)<0)return 2;
        if(op==1){
            if(live[index] || length<984 || length>NXVK_BLOB_MAX || exact(0,blob,length,0))return 2;
            if(memcmp(blob,"PS2D",4) || u32(blob+964)!=0x10000u)return 2;
            fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return 2;
            if(exact(fd,blob,length,1)){close(fd);return 2;}
            if(close(fd))return 2;
            live[index]=1;
        }else if(op==2){
            if(length || !live[index] || unlink(path))return 2;
            live[index]=0;
        }else if(op==3){
            if(length || index)return 2;
            for(i=0;i<NXVK_SLOTS;++i)if(live[i])return 2;
            if(rmdir(directory))return 2;
            return ack(op,serial,index,tag)?2:0;
        }else return 2;
        if(ack(op,serial,index,tag))return 2;
    }
    /* Error/signal/EOF intentionally leaves private orphans. Deleting on a
     * broken connection could race a still-live renderer. No crash cleanup. */
}
