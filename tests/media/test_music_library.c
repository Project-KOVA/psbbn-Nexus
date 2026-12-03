#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include "mp3_stream.h"
#include "music_map.h"
#include "music_source.h"
#include "nexus_mmce_internal.h"
#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
extern int nxmp3_player_open(const char *,int,int);
extern int nxmp3_player_read(int,void *,unsigned int);
extern int nxmp3_player_seek(int,int,int);
extern int nxmp3_player_close(int);
static const char *image,*local_root,*exfat_root,*map_path;
static int raw_fd=-1,map_fd=-1,bad_map,missing,wrong_device,refresh_pending;
static unsigned int reads;
static char translated[2048];
static const char *local(const char *p){
 static const char prefix[]="/opt2/MusicCh/contents/NEXUS_MP3/files/";
 if(!strncmp(p,prefix,sizeof(prefix)-1)){snprintf(translated,sizeof(translated),"%s/%s",local_root,p+sizeof(prefix)-1);return translated;}
 return p;
}
int nxmp3_original_open(const char *p,int flags,int mode){
 int fd;
 if(!strcmp(p,NXMP3_MAP_PATH)||!strcmp(p,NXMP3_REFRESH_MAP)){fd=open(map_path,flags,mode);map_fd=fd;return fd;}
 if(!strcmp(p,NXMP3_REFRESH_PENDING))return refresh_pending?open("/dev/null",O_RDONLY):-1;
 if(missing)return -1;
 if(!strcmp(p,NX_MMCE_INTERNAL_PATH)){fd=open(image,flags,mode);raw_fd=fd;return fd;}
 return open(local(p),flags,mode);
}
int nxmp3_original_read(int fd,void *p,unsigned int n){
 off_t at=lseek(fd,0,SEEK_CUR);int result;
 if(n>4093)n=4093; /* Exercise short physical reads, including directory I/O. */
 result=(int)read(fd,p,n);++reads;
 if(bad_map&&fd==map_fd&&at==0&&result>20)((unsigned char *)p)[16]^=1;
 return result;
}
int nxmp3_original_seek(int fd,int at,int w){return (int)lseek(fd,at,w);}
int nxmp3_original_close(int fd){if(fd==map_fd)map_fd=-1;if(fd==raw_fd)raw_fd=-1;return close(fd);}
int nxmp3_original_lock(pthread_mutex_t *m){return pthread_mutex_lock(m);}
int nxmp3_original_unlock(pthread_mutex_t *m){return pthread_mutex_unlock(m);}
int nxmp3_raw_fstat64(int fd,void *p){
 struct stat st;unsigned int *words=p;assert(!fstat(fd,&st));memset(p,0,104);
 words[6]=fd==raw_fd?(wrong_device?0100000:0060000):0100000;words[10]=NX_MMCE_INTERNAL_RDEV;
 words[14]=(unsigned int)st.st_size;words[15]=(unsigned int)((uint64_t)st.st_size>>32);return 0;
}
int nxmp3_original_ioctl(int fd,unsigned int op,void *p){
 struct stat st;assert(fd==raw_fd&&!fstat(fd,&st));
 if(op==0x40041272u)*(uint64_t *)p=(uint64_t)st.st_size;
 else {assert(op==0x20001260u);*(unsigned int *)p=(unsigned int)((uint64_t)st.st_size/512);}
 return 0;
}
int nxmp3_raw_seek64(int fd,unsigned int hi,unsigned int lo,void *result){
 uint64_t at=(uint64_t)hi<<32|lo;off_t n=lseek(fd,(off_t)at,0);if(n<0)return -1;*(uint64_t *)result=(uint64_t)n;return 0;
}
static unsigned int u32(const unsigned char *p){return p[0]|(unsigned int)p[1]<<8|(unsigned int)p[2]<<16|(unsigned int)p[3]<<24;}
static void put32(unsigned char *p,unsigned int n){unsigned int i;for(i=0;i<4;++i)p[i]=(unsigned char)(n>>(i*8));}
static unsigned char *reference(const nxmp3_record *r){
 FILE *f;char path[2048];unsigned char *mp3,*pcm;unsigned int at=0,out=0;int n,samples,i;
 mp3dec_t dec;mp3dec_frame_info_t info;short frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
 if(r->source)snprintf(path,sizeof(path),"%s/%s",exfat_root,r->path+6);else snprintf(path,sizeof(path),"%s",local(r->path));
 f=fopen(path,"rb");assert(f);mp3=malloc(r->bytes);pcm=malloc(r->pcm_bytes);assert(mp3&&pcm);
 assert(fread(mp3,1,r->bytes,f)==r->bytes);fclose(f);
 if(!memcmp(mp3,"ID3",3))at=10+(mp3[6]<<21)+(mp3[7]<<14)+(mp3[8]<<7)+mp3[9];
 mp3dec_init(&dec);
 while(at<r->bytes){
  samples=mp3dec_decode_frame(&dec,mp3+at,(int)(r->bytes-at),frame,&info);if(!info.frame_bytes)break;at+=(unsigned int)info.frame_bytes;
  if(!samples)continue;
  assert(info.hz==44100);
  if(info.channels==1)for(i=samples-1;i>=0;--i)frame[2*i]=frame[2*i+1]=frame[i];
  n=samples*4;assert(out+(unsigned int)n<=r->pcm_bytes);memcpy(pcm+out,frame,(size_t)n);out+=(unsigned int)n;
 }
 assert(out==r->pcm_bytes);free(mp3);return pcm;
}
int main(int argc,char **argv){
 FILE *f;unsigned char *map,*saved,buf[65536],*pcm;long size;unsigned int count,i,before;nxmp3_record r,bad;char alias[256];int fd,n;
 int refresh=argc==6&&!strcmp(argv[5],"--refresh");
 assert(argc==5||refresh);image=argv[1];local_root=argv[2];exfat_root=argv[3];map_path=argv[4];
 f=fopen(map_path,"rb");assert(f);fseek(f,0,2);size=ftell(f);rewind(f);map=malloc((size_t)size);saved=malloc((size_t)size);assert(map&&saved);assert(fread(map,1,(size_t)size,f)==(size_t)size);fclose(f);memcpy(saved,map,(size_t)size);
 count=u32(map+8);assert(count==(refresh?1u:3u));
 for(i=0;i<count;++i){
  assert(!nxmp3_record_decode(map+24+i*NXMP3_MAP_RECORD,&r));pcm=reference(&r);
  snprintf(alias,sizeof(alias),NXMP3_MANAGED_ROOT "%c%08x/track%02u.pcm",refresh?'R':'A',r.album,r.track);
  if(refresh){refresh_pending=1;assert(nxmp3_player_open(alias,0,0)==-1);refresh_pending=0;}
  fd=nxmp3_player_open(alias,0,0);assert(fd>=0);assert(nxmp3_player_open(alias,0,0)==-1);
  if (refresh) {
   const unsigned int stock_read = 282240;
   unsigned char *batch = malloc(stock_read);
   assert(batch && r.pcm_bytes >= stock_read);
   assert(nxmp3_player_read(fd, batch, stock_read) == (int)stock_read);
   assert(!memcmp(batch, pcm, stock_read));
   free(batch);
  }
  before=reads;assert(nxmp3_player_seek(fd,0,2)==(int)r.pcm_bytes&&reads==before);assert(nxmp3_player_read(fd,buf,4)==0);
  assert(nxmp3_player_seek(fd,0,0)==0);assert(nxmp3_player_read(fd,buf,sizeof(buf))==(int)sizeof(buf));assert(!memcmp(buf,pcm,sizeof(buf)));
  assert(nxmp3_player_seek(fd,(int)r.pcm_bytes/2,0)==(int)r.pcm_bytes/2);n=nxmp3_player_read(fd,buf,sizeof(buf));assert(n==(int)sizeof(buf)&&!memcmp(buf,pcm+r.pcm_bytes/2,sizeof(buf)));
  assert(nxmp3_player_seek(fd,0,0)==0);assert(nxmp3_player_read(fd,buf,4096)==4096&&!memcmp(buf,pcm,4096));
  assert(nxmp3_player_close(fd)==0);
  alias[strlen(alias)-3]='m';alias[strlen(alias)-2]='p';alias[strlen(alias)-1]='3';
  fd=nxmp3_player_open(alias,0,0);assert(fd>=0);assert(nxmp3_player_close(fd)==0);
  bad=r;bad.prefix_crc^=1;assert(nxmp3_source_open(&bad)==-1);
  bad=r;++bad.bytes;assert(nxmp3_source_open(&bad)==-1);
  if(r.source){bad=r;++bad.serial;assert(nxmp3_source_open(&bad)==-1);bad=r;++bad.modified;assert(nxmp3_source_open(&bad)==-1);wrong_device=1;assert(nxmp3_source_open(&r)==-1);wrong_device=0;}
  bad_map=1;assert(nxmp3_player_open(alias,0,0)==-1);bad_map=0;missing=1;assert(nxmp3_player_open(alias,0,0)==-1);missing=0;
  free(pcm);
 }
 if(refresh){puts("Refreshed Album and Favorites URIs play from the produced map. Pending map is blocked.");free(map);free(saved);return 0;}
 /* Duplicate alias with otherwise valid records and a fresh checksum. */
 memcpy(map+24+NXMP3_MAP_RECORD,map+24,8);put32(map+16,nxmp3_crc(~0u,map+24,(unsigned int)size-24)^~0u);
 f=fopen(map_path,"wb");assert(f);assert(fwrite(map,1,(size_t)size,f)==(size_t)size);fclose(f);
 assert(!nxmp3_record_decode(saved+24,&r));snprintf(alias,sizeof(alias),"/opt2/MusicCh/contents/NEXUS_MP3/A%08x/track%02u.mp3",r.album,r.track);assert(nxmp3_player_open(alias,0,0)==-1);
 f=fopen(map_path,"wb");assert(f);assert(fwrite(saved,1,(size_t)size,f)==(size_t)size);fclose(f);
 puts("Three saved tracks: Album/Favorites mapping, tagged VBR/mono, PCM/seek equality, exFAT source identity, CRC/missing/duplicate rejection and close/reopen passed.");free(map);free(saved);return 0;
}
