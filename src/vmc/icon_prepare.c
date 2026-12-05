/* SPDX-License-Identifier: MIT. Independent parser; pinned open-bn format research. */
#include "nexus_vmc_icon.h"
#include <string.h>

struct nxvi_job {
    nxv_card *card;
    nxv_save_ref save;
    nxv_file_ref file;
    nxv_u32 cursor,used,length,phase;
    int status;
    nxvi_icon result;
    unsigned char sys[964],model[NXVI_MODEL_BYTES],texture[32768];
};
typedef char nxvi_fits[(sizeof(nxvi_job)<=NXVI_WORKSPACE)?1:-1];
typedef char nxvi_float_width[(sizeof(float)==4)?1:-1];
static nxv_u32 u32(const unsigned char *p) {
    return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);
}
static nxv_u16 u16(const unsigned char *p) { return (nxv_u16)((unsigned)p[0]|((unsigned)p[1]<<8)); }
static void put32(unsigned char *p,nxv_u32 n) {
    p[0]=(unsigned char)n;p[1]=(unsigned char)(n>>8);p[2]=(unsigned char)(n>>16);p[3]=(unsigned char)(n>>24);
}
static float value(const unsigned char *p) { float f; memcpy(&f,p,4); return f; }
static int finite32(const unsigned char *p) {
    nxv_u32 bits=u32(p)&0x7fffffffu;
    /* EE subnormal handling differs from the host: accept zero or normal finite. */
    return bits==0 || (bits>=0x00800000u && bits<0x7f800000u);
}
static void close_file(nxvi_job *j) {
    if(j->file.session) nxv_close_file(j->card,j->file);
    memset(&j->file,0,sizeof(j->file));
}
static int fail(nxvi_job *j,int status) {
    close_file(j); j->status=status; memset(&j->result,0,sizeof(j->result)); return status;
}
static int fallback(nxvi_job *j,unsigned int reason) {
    close_file(j); j->result.model=0; j->result.model_bytes=0;
    j->result.decoded_model_bytes=0; j->result.texture_bytes=0;
    j->result.reason=reason; j->status=NXVI_FALLBACK; return NXVI_FALLBACK;
}
static int safe_name(const unsigned char *raw,char *out,int required) {
    unsigned int n;
    for(n=0;n<64 && raw[n];n++) {
        unsigned char c=raw[n];
        if(n>=32 || c<32 || c==127 || c=='/' || c=='\\' || c==':' || c=='"' ||
           c=='*' || c=='?' || c=='<' || c=='>' || c=='|') return 0;
        out[n]=(char)c;
    }
    if(n>=64 || (!n && required)) return 0;
    out[n]=0; return strcmp(out,".") && strcmp(out,"..");
}
static int iconsys(nxvi_job *j) {
    unsigned int at,n=0,break_ok=0; nxv_u16 split; char other[33];
    if(memcmp(j->sys,"PS2D",4) || u16(j->sys+4) || u32(j->sys+12)>128) return 0;
    for(at=16;at<80;at+=4) if(u32(j->sys+at)>255) return 0;
    for(at=80;at<192;at+=4)
        if(!finite32(j->sys+at) || (u32(j->sys+at)&0x7fffffffu)>0x41800000u) return 0;
    split=u16(j->sys+6);
    while(n<64 && j->sys[192+n]) {
        unsigned char c=j->sys[192+n];
        if(n==split) break_ok=1;
        if((c>=0x81 && c<=0x9f) || (c>=0xe0 && c<=0xef)) {
            unsigned char trail;
            if(n+1>=64) return 0;
            trail=j->sys[192+n+1];
            if(!((trail>=0x40 && trail<=0x7e) || (trail>=0x80 && trail<=0xfc))) return 0;
            n+=2;
        } else {
            if(!((c>=32 && c<=126) || (c>=0xa1 && c<=0xdf))) return 0;
            ++n;
        }
    }
    if(!split || split==n) break_ok=1;
    if(!break_ok || !safe_name(j->sys+260,j->result.model_name,1) ||
       !safe_name(j->sys+324,other,0) || !safe_name(j->sys+388,other,0)) return 0;
    memcpy(j->result.title_sjis,j->sys+192,n); j->result.title_sjis[n]=0;
    /* Match the stock loader's 64-byte title boundary in this private copy. */
    memset(j->sys+256,0,4); j->result.title_break=split; j->result.icon_sys=j->sys; return 1;
}
static int model(nxvi_job *j) {
    nxv_u32 shapes,flags,vertices,at,entries,i,k,mask=0,offsets[8],counts[8],decoded,texture_at;
    unsigned char *p=j->model; float frame,speed;
    if(j->length<40 || u32(p)!=0x10000u) return NXVI_BAD_MODEL;
    shapes=u32(p+4); flags=u32(p+8); vertices=u32(p+16);
    if(flags&~15u) return NXVI_UNSUPPORTED_MODEL; /* packed cache format excluded */
    if(!shapes || shapes>8 || vertices<3 || vertices>1800 || vertices%3 ||
       !finite32(p+12) || (u32(p+12)&0x7fffffffu)>0x41800000u ||
       ((flags&8u) && !(flags&4u))) return NXVI_BAD_MODEL;
    at=20+(shapes*8+16)*vertices;
    if(at>j->length || j->length-at<20 || u32(p+at)!=1) return NXVI_BAD_MODEL;
    frame=(float)u32(p+at+4); speed=value(p+at+8); entries=u32(p+at+16);
    if(frame<1 || frame>3600 || !finite32(p+at+8) || speed<=0 || speed>16 ||
       u32(p+at+12)>=(nxv_u32)frame || !entries || entries>shapes) return NXVI_BAD_MODEL;
    at+=20;
    for(i=0;i<entries;i++) {
        nxv_u32 shape,count; float previous=-1;
        if(at>j->length || j->length-at<8) return NXVI_BAD_MODEL;
        shape=u32(p+at); count=u32(p+at+4); at+=8;
        if(shape>=shapes || (mask&(1u<<shape)) || !count || count>10 ||
           count>(j->length-at)/8) return NXVI_BAD_MODEL;
        mask|=1u<<shape; offsets[i]=at; counts[i]=count;
        for(k=0;k<count;k++) {
            float time=value(p+at),weight=value(p+at+4);
            if(!finite32(p+at) || !finite32(p+at+4) || time<0 || time>frame ||
               time<=previous || (k && time-previous<0.0009765625f) ||
               weight<0 || weight>1) return NXVI_BAD_MODEL;
            previous=time; at+=8;
        }
    }
    /* Nonnegative piecewise-linear weights: their sum is positive everywhere
     * if positive at every channel key/end point. Prevent stock 1/0 normalize. */
    for(i=0;i<entries;i++) for(k=0;k<counts[i]+2;k++) {
        float time=k<counts[i]?value(p+offsets[i]+k*8):k==counts[i]?0:frame,total=0;
        nxv_u32 channel;
        for(channel=0;channel<entries;channel++) {
            nxv_u32 key; const unsigned char *lo=p+offsets[channel],*hi=lo;
            for(key=0;key<counts[channel];key++) {
                hi=p+offsets[channel]+key*8;
                if(time<value(hi)) break;
                lo=hi;
            }
            if(lo==hi) total+=value(lo+4);
            else total+=value(lo+4)+(value(hi+4)-value(lo+4))*(time-value(lo))/(value(hi)-value(lo));
        }
        if(!(total>=0.0009765625f)) return NXVI_BAD_MODEL;
    }
    texture_at=at;
    if(flags&4u) {
        if(flags&8u) {
            nxv_u32 bytes,end,pixels=0;
            if(at>j->length || j->length-at<4) return NXVI_BAD_MODEL;
            bytes=u32(p+at); at+=4;
            if(!bytes || bytes%2 || bytes>j->length-at) return NXVI_BAD_MODEL;
            end=at+bytes;
            while(at<end) {
                int run; nxv_u32 amount;
                if(end-at<2) return NXVI_BAD_MODEL;
                run=(int)u16(p+at); if(run>=32768) run-=65536; at+=2;
                amount=(nxv_u32)(run<0?-run:run);
                if(!amount || amount>16384-pixels) return NXVI_BAD_MODEL;
                if(run>0) {
                    if(end-at<2) return NXVI_BAD_MODEL;
                    for(k=0;k<amount;k++) memcpy(j->texture+(pixels+k)*2,p+at,2);
                    at+=2;
                } else {
                    if(amount>(end-at)/2) return NXVI_BAD_MODEL;
                    memcpy(j->texture+pixels*2,p+at,amount*2); at+=amount*2;
                }
                pixels+=amount;
            }
            if(pixels!=16384 || j->length-at>3) return NXVI_BAD_MODEL;
            while(at<j->length) if(p[at++]) return NXVI_BAD_MODEL;
            if(texture_at>NXVI_MODEL_BYTES-32768) return NXVI_TOO_LARGE;
            memcpy(p+texture_at,j->texture,32768); put32(p+8,flags&~8u);
        } else if(j->length-at!=32768) return NXVI_BAD_MODEL;
        at=texture_at+32768;
    } else if(at!=j->length) return NXVI_BAD_MODEL;
    decoded=((shapes-1)*6+36)*vertices;
    j->result.model=p; j->result.model_bytes=at;
    j->result.decoded_model_bytes=(decoded+3)&~3u;
    j->result.texture_bytes=(flags&4u)?32768u:0u;
    return 0;
}
size_t nxvi_workspace_bytes(void) { return sizeof(nxvi_job); }
int nxvi_begin(nxvi_workspace *work,nxv_card *card,nxv_save_ref save,nxvi_job **out) {
    nxvi_job *j; nxv_save info; int r;
    if(!out) return NXV_ARGUMENT;
    *out=0;
    if(!work || !card) return NXV_ARGUMENT;
    r=nxv_get_save(card,save.index,&info); if(r!=NXV_OK) return r;
    if(info.reference.session!=save.session) return NXV_STALE;
    j=(nxvi_job *)work; memset(j,0,sizeof(*j)); j->card=card; j->save=save; j->status=NXV_MORE;
    if(info.entry.mode&0x1000u) {
        r=nxv_ps1_title(card,save,j->result.title_sjis);
        if(r==NXV_OK || r==NXV_END) fallback(j,NXVI_NO_MODEL);
        else if(r!=NXV_ARGUMENT) return fail(j,r);
    }
    *out=j; return NXV_MORE;
}
int nxvi_step(nxvi_job *j,unsigned int units) {
    unsigned int u; nxv_save save; int r;
    if(!j || !units || units>8) return NXV_ARGUMENT;
    if(j->status<0) return j->status;
    r=nxv_get_save(j->card,j->save.index,&save); if(r!=NXV_OK) return fail(j,r);
    if(save.reference.session!=j->save.session) return fail(j,NXV_STALE);
    if(j->status!=NXV_MORE) return j->status;
    for(u=0;u<units && j->status==NXV_MORE;u++) {
        if(j->phase==0 || j->phase==2) {
            nxv_entry entry; nxv_file_ref ref;
            r=nxv_next_file(j->card,j->save,&j->cursor,&entry,&ref);
            if(r==NXV_MORE) continue;
            if(r==NXV_END) return fallback(j,j->phase==0?NXVI_NO_SYS:NXVI_NO_MODEL);
            if(r!=NXV_OK) return fail(j,r);
            if(entry.directory) continue;
            if(strcmp(entry.name,j->phase==0?"icon.sys":j->result.model_name)) { nxv_close_file(j->card,ref); continue; }
            j->file=ref; j->length=entry.length; j->used=0;
            if((j->phase==0 && entry.length!=964) || !entry.length)
                return fallback(j,j->phase==0?NXVI_BAD_SYS:NXVI_BAD_MODEL);
            if(j->phase==2 && entry.length>NXVI_MODEL_BYTES) return fallback(j,NXVI_TOO_LARGE);
            ++j->phase;
        } else if(j->phase==1 || j->phase==3) {
            nxv_u32 count,bytes=j->length-j->used;
            unsigned char *buffer=j->phase==1?j->sys:j->model;
            if(bytes>4096) bytes=4096;
            r=nxv_read_file(j->card,j->file,j->used,buffer+j->used,bytes,&count);
            if(r!=NXV_OK) return fail(j,r);
            if(count!=bytes) return fail(j,NXV_IO);
            j->used+=count;
            if(j->used==j->length) {
                close_file(j);
                if(j->phase==1) {
                    if(!iconsys(j)) { memset(&j->result,0,sizeof(j->result)); return fallback(j,NXVI_BAD_SYS); }
                    j->phase=2; j->cursor=0;
                } else j->phase=4;
            }
        } else {
            r=model(j); if(r) return fallback(j,(unsigned int)r);
            j->status=NXV_OK;
        }
    }
    return j->status;
}
int nxvi_result(nxvi_job *j,nxvi_icon *out) {
    nxv_save save; int r;
    if(!j || !out) return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));
    if(j->status<0) return j->status;
    r=nxv_get_save(j->card,j->save.index,&save); if(r!=NXV_OK) return fail(j,r);
    if(save.reference.session!=j->save.session) return fail(j,NXV_STALE);
    if(j->status==NXV_MORE) return NXV_NOT_READY;
    *out=j->result; return j->status;
}
void nxvi_cancel(nxvi_job *j) { if(j) fail(j,NXV_CANCELED); }
