/* SPDX-License-Identifier: MIT. Deterministic integer-only jacket composition. */
#include "nexus_ps1_art.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
extern unsigned long crc32(unsigned long,const unsigned char *,unsigned int);
extern int uncompress(unsigned char *,unsigned long *,const unsigned char *,unsigned long);
extern int compress2(unsigned char *,unsigned long *,const unsigned char *,unsigned long,int);
static uint32_t big(const unsigned char *p)
{ return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3]; }
static void put(unsigned char *p,uint32_t v)
{ p[0]=(unsigned char)(v>>24);p[1]=(unsigned char)(v>>16);p[2]=(unsigned char)(v>>8);p[3]=(unsigned char)v; }
static unsigned paeth(unsigned a,unsigned b,unsigned c)
{
    int p=(int)a+(int)b-(int)c,pa=p-(int)a,pb=p-(int)b,pc=p-(int)c;
    if(pa<0)pa=-pa;
    if(pb<0)pb=-pb;
    if(pc<0)pc=-pc;
    return pa<=pb&&pa<=pc?a:pb<=pc?b:c;
}
static unsigned char *decode(const unsigned char *data,size_t bytes,unsigned *w,unsigned *h)
{
    unsigned channels=0,width=0,height=0,y,x;size_t at=8,used=0,stride,total;
    unsigned char *packed=NULL,*raw=NULL,*rgba=NULL;int done=0,started=0,ended=0;
    if(!data||bytes<45||bytes>NX_PS1_PNG_MAX||memcmp(data,"\211PNG\r\n\032\n",8))return NULL;
    packed=malloc(bytes);if(!packed)return NULL;
    while(bytes-at>=12) {
        uint32_t n=big(data+at);const unsigned char *type=data+at+4,*p=data+at+8;
        if(n>bytes-at-12||crc32(0,type,n+4)!=big(p+n))goto end;
        if(at==8) {
            if(n!=13||memcmp(type,"IHDR",4)||p[8]!=8||p[10]||p[11]||p[12])goto end;
            width=big(p);height=big(p+4);channels=p[9]==2?3:p[9]==6?4:0;
            if(!channels||!width||width>512||!height||height>512)goto end;
        } else if(!memcmp(type,"IDAT",4)) {
            if(ended||n>bytes-used)goto end;
            memcpy(packed+used,p,n);used+=n;started=1;
        } else if(!memcmp(type,"IEND",4)) {
            if(n||!started||at+12!=bytes)goto end;
            done=1;break;
        } else {
            if(started)ended=1;
            if(!memcmp(type,"IHDR",4)||!memcmp(type,"tRNS",4)||!(type[0]&32))goto end;
        }
        at+=(size_t)n+12;
    }
    if(!done)goto end;
    stride=(size_t)width*channels;total=(stride+1)*height;
    raw=malloc(total);if(!raw)goto end;
    {unsigned long length=(unsigned long)total;if(uncompress(raw,&length,packed,(unsigned long)used)||length!=total)goto end;}
    rgba=malloc((size_t)width*height*4);if(!rgba)goto end;
    for(y=0;y<height;y++) {
        unsigned char *row=raw+y*(stride+1)+1,*prior=y?row-stride-1:NULL;unsigned filter=row[-1];
        if(filter>4)goto bad_rgba;
        for(x=0;x<stride;x++) {
            unsigned a=x>=channels?row[x-channels]:0,b=prior?prior[x]:0,c=prior&&x>=channels?prior[x-channels]:0;
            row[x]=(unsigned char)(row[x]+(filter==1?a:filter==2?b:filter==3?(a+b)/2:filter==4?paeth(a,b,c):0));
        }
        for(x=0;x<width;x++) {
            unsigned char *target=rgba+((size_t)y*width+x)*4;
            memcpy(target,row+x*channels,3);target[3]=channels==4?row[x*channels+3]:255;
        }
    }
    *w=width;*h=height;free(raw);free(packed);return rgba;
bad_rgba:free(rgba);rgba=NULL;
end:free(raw);free(packed);return NULL;
}
static size_t chunk(unsigned char *out,const char *type,const unsigned char *data,size_t bytes)
{
    put(out,(uint32_t)bytes);memcpy(out+4,type,4);if(bytes)memcpy(out+8,data,bytes);
    put(out+8+bytes,(uint32_t)crc32(0,out+4,(unsigned int)bytes+4));return bytes+12;
}
int nx_ps1_frame_png(const void *frame,size_t frame_bytes,const void *cover,size_t cover_bytes,unsigned char **out,size_t *bytes)
{
    unsigned width,height,longest,draw_w,draw_h,left,top,x,y;unsigned char *rgba=NULL,*art=NULL,*rows=NULL,*compressed=NULL,*png=NULL;
    size_t raw_bytes=256u*(256u*4u+1u),at;unsigned long packed=NX_PS1_PNG_MAX;unsigned char ihdr[13]={0};int result=-1;
    if(!out||!bytes)return -1;
    *out=NULL;*bytes=0;
    rgba=decode(frame,frame_bytes,&width,&height);if(!rgba||width!=256||height!=256)goto end;
    art=decode(cover,cover_bytes,&width,&height);if(!art)goto end;
    /* Same cover rectangle as the pinned installer: 197x197 at +42+27.
     * Nearest sampling is deliberate: bounded refresh cost, no floating point. */
    longest=width>height?width:height;
    draw_w=(width*197+longest/2)/longest;draw_h=(height*197+longest/2)/longest;
    if(!draw_w)draw_w=1;
    if(!draw_h)draw_h=1;
    left=42+(197-draw_w)/2;top=27+(197-draw_h)/2;
    for(y=0;y<draw_h;y++)for(x=0;x<draw_w;x++) {
        const unsigned char *s=art+((size_t)(y*height/draw_h)*width+x*width/draw_w)*4;
        unsigned char *d=rgba+((size_t)(y+top)*256+x+left)*4;unsigned k,a=s[3],da=d[3],den=a*255+da*(255-a);
        for(k=0;k<3;k++)d[k]=den?(unsigned char)((s[k]*a*255+d[k]*da*(255-a)+den/2)/den):0;
        d[3]=(unsigned char)((den+127)/255);
    }
    rows=malloc(raw_bytes);compressed=malloc(NX_PS1_PNG_MAX);png=malloc(NX_PS1_PNG_MAX+100);
    if(!rows||!compressed||!png)goto end;
    for(y=0;y<256;y++){rows[y*1025]=0;memcpy(rows+y*1025+1,rgba+y*1024,1024);}
    if(compress2(compressed,&packed,rows,(unsigned long)raw_bytes,1))goto end;
    memcpy(png,"\211PNG\r\n\032\n",8);put(ihdr,256);put(ihdr+4,256);ihdr[8]=8;ihdr[9]=6;
    at=8;at+=chunk(png+at,"IHDR",ihdr,13);at+=chunk(png+at,"IDAT",compressed,(size_t)packed);at+=chunk(png+at,"IEND",NULL,0);
    *out=png;*bytes=at;png=NULL;result=0;
end:free(png);free(compressed);free(rows);free(art);free(rgba);return result;
}
