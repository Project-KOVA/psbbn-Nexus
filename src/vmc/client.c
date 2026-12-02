/* SPDX-License-Identifier: MIT. Complete-frame/READY/request/generation state. */
#include "nexus_vmc_client.h"
#include <string.h>
struct nxvc_client {
    nxvc_io io;
    nxv_u64 tag,last_tag;
    int state,status,exit_status,fresh,stopped,saw_card,ready_pending,result_pending;
    nxv_u32 expected,seen,serial,opcode,index,tx_used,h_used,p_used;
    nxvw_frame frame,result;
    unsigned char header[NXVW_HEADER_BYTES],command[NXVW_COMMAND_BYTES],card[24];
    unsigned char rows[256][NXVW_SAVE_BYTES],payload[NXVW_MAX_PAYLOAD];
};
typedef char nxvc_fits[(sizeof(nxvc_client)<=NXVC_WORKSPACE)?1:-1];
static nxv_u32 u32(const unsigned char *p) {
    return (nxv_u32)p[0]|((nxv_u32)p[1]<<8)|((nxv_u32)p[2]<<16)|((nxv_u32)p[3]<<24);
}
static void put32(unsigned char *p,nxv_u32 n) {
    p[0]=(unsigned char)n;p[1]=(unsigned char)(n>>8);p[2]=(unsigned char)(n>>16);p[3]=(unsigned char)(n>>24);
}
static int retire(nxvc_client *c,int status) {
    if(c->state==NXVC_CLOSED)return c->status;
    if(c->state!=NXVC_RETIRING)c->status=status;
    c->state=NXVC_RETIRING;c->fresh=0;c->ready_pending=0;c->result_pending=0;c->seen=0;
    if(!c->stopped){c->stopped=1;c->io.stop(c->io.context);}
    return c->status;
}
void nxvc_retire(nxvc_client *c,nxv_u64 tag){if(c && tag && c->tag==tag)retire(c,NXV_CANCELED);}
static int reap(nxvc_client *c) {
    int status=0,r=c->io.reap(c->io.context,&status);
    if(r<0){retire(c,NXV_IO);return NXV_MORE;}
    if(!r)return NXV_MORE;
    if(c->state!=NXVC_RETIRING)retire(c,NXV_STALE);
    c->exit_status=status;c->io.close(c->io.context);c->state=NXVC_CLOSED;c->tag=0;
    return c->status;
}
nxvc_client *nxvc_init(nxvc_workspace *work) {
    nxvc_client *c;
    if(!work)return 0;
    c=(nxvc_client *)work;memset(c,0,sizeof(*c));return c;
}
size_t nxvc_workspace_bytes(void){return sizeof(nxvc_client);}
int nxvc_available(nxvc_client *c,nxv_u64 tag) {
    if(!c || !tag || tag<=c->last_tag)return NXV_ARGUMENT;
    return c->state==NXVC_CLOSED?NXV_OK:NXV_LIMIT;
}
int nxvc_open(nxvc_client *c,const nxvc_io *io,nxv_u64 tag) {
    int r=nxvc_available(c,tag);
    if(r!=NXV_OK)return r;
    if(!io || !io->read || !io->write || !io->reap || !io->stop || !io->close)return NXV_ARGUMENT;
    c->io=*io;c->tag=tag;c->last_tag=tag;c->state=NXVC_LOADING;c->status=NXV_MORE;c->exit_status=0;
    c->fresh=0;c->stopped=0;c->saw_card=0;c->ready_pending=0;c->result_pending=0;
    c->expected=0;c->seen=0;c->serial=0;c->opcode=0;c->index=0;c->tx_used=0;c->h_used=0;c->p_used=0;
    memset(&c->frame,0,sizeof(c->frame));memset(&c->result,0,sizeof(c->result));return NXV_MORE;
}
static int accept(nxvc_client *c) {
    nxvw_frame *f=&c->frame;int r=nxvw_validate_payload(f,c->payload,f->payload_bytes);
    if(r!=NXV_OK)return retire(c,r);
    if(f->type==NXVW_ERROR)return retire(c,f->status);
    if(c->state==NXVC_LOADING && !c->ready_pending) {
        if(!c->saw_card) {
            if(f->type!=NXVW_CARD)return retire(c,NXV_CORRUPT);
            memcpy(c->card,c->payload,24);c->expected=u32(c->payload+20);c->saw_card=1;
        } else if(c->seen<c->expected) {
            if(f->type!=NXVW_ROW || f->index!=c->seen || u32(c->payload+64)>u32(c->card) ||
               u32(c->payload+68)>u32(c->card)/u32(c->card+4))return retire(c,NXV_CORRUPT);
            memcpy(c->rows[c->seen++],c->payload,NXVW_SAVE_BYTES);
        } else {
            if(f->type!=NXVW_READY)return retire(c,NXV_CORRUPT);
            c->ready_pending=1;
        }
    } else if(c->state==NXVC_WAITING && !c->result_pending) {
        if(c->tx_used!=NXVW_COMMAND_BYTES || f->request!=c->serial || f->index!=c->index ||
           f->type!=(c->opcode==NXVW_GET_INFO?NXVW_INFO:NXVW_ICON))return retire(c,NXV_CORRUPT);
        if(f->type==NXVW_INFO && memcmp(c->payload,c->rows[c->index],NXVW_SAVE_BYTES))return retire(c,NXV_CORRUPT);
        c->result=*f;c->result_pending=1;
    } else return retire(c,NXV_CORRUPT);
    c->h_used=0;c->p_used=0;return NXV_OK;
}
static int drain(nxvc_client *c) {
    unsigned char byte;int r=c->io.read(c->io.context,&byte,1);
    if(r==NXVC_AGAIN)return NXV_OK;
    return retire(c,r==0?NXV_STALE:r<0?NXV_IO:NXV_CORRUPT);
}
int nxvc_poll(nxvc_client *c,unsigned int units) {
    unsigned int u;int r,quiet=0;
    if(!c || !units || units>8)return NXV_ARGUMENT;
    c->fresh=0;
    if(c->state==NXVC_CLOSED)return c->status;
    reap(c);
    if(c->state==NXVC_CLOSED)return c->status;
    if(c->state==NXVC_RETIRING)return NXV_MORE;
    if(c->state==NXVC_WAITING && c->tx_used<NXVW_COMMAND_BYTES) {
        unsigned int left=NXVW_COMMAND_BYTES-c->tx_used;
        r=c->io.write(c->io.context,c->command+c->tx_used,left);
        if(r!=NXVC_AGAIN) {
            if(r<=0 || (unsigned int)r>left)return retire(c,NXV_IO);
            c->tx_used+=(unsigned int)r;
        }
    }
    for(u=0;u<units;u++) {
        unsigned int needed;unsigned char *out;
        if(c->ready_pending || c->result_pending || c->state==NXVC_IDLE || c->state==NXVC_RESULT)break;
        if(c->h_used<NXVW_HEADER_BYTES){needed=NXVW_HEADER_BYTES-c->h_used;out=c->header+c->h_used;}
        else {needed=c->frame.payload_bytes-c->p_used;out=c->payload+c->p_used;if(needed>4096)needed=4096;}
        r=c->io.read(c->io.context,out,needed);
        if(r==NXVC_AGAIN){quiet=1;break;}
        if(r<=0 || (unsigned int)r>needed)return retire(c,r==0?NXV_STALE:NXV_IO);
        if(c->h_used<NXVW_HEADER_BYTES) {
            c->h_used+=(unsigned int)r;
            if(c->h_used<NXVW_HEADER_BYTES)continue;
            r=nxvw_decode_header(c->header,NXVW_HEADER_BYTES,c->tag,&c->frame);
            if(r!=NXV_OK)return retire(c,r);
        } else c->p_used+=(unsigned int)r;
        if(c->p_used==c->frame.payload_bytes && accept(c)!=NXV_OK)return c->status;
    }
    if(c->ready_pending || c->result_pending || c->state==NXVC_IDLE || c->state==NXVC_RESULT) {
        if(drain(c)!=NXV_OK)return c->status;
        quiet=1;
    }
    reap(c);
    if(c->state==NXVC_CLOSED)return c->status;
    if(c->state==NXVC_RETIRING)return NXV_MORE;
    if(quiet) {
        c->fresh=1;
        if(c->ready_pending){c->ready_pending=0;c->state=NXVC_IDLE;c->status=NXV_OK;}
        if(c->result_pending){c->result_pending=0;c->state=NXVC_RESULT;c->status=NXV_OK;}
    }
    return c->state==NXVC_IDLE || c->state==NXVC_RESULT?NXV_OK:NXV_MORE;
}
static int readable(nxvc_client *c,nxv_u64 tag) {
    if(!c)return NXV_ARGUMENT;
    if(c->state==NXVC_CLOSED || c->state==NXVC_RETIRING)return c->status<0?c->status:NXV_STALE;
    if(!tag || c->tag!=tag)return NXV_STALE;
    if(!c->fresh || c->state==NXVC_LOADING)return NXV_NOT_READY;
    return NXV_OK;
}
int nxvc_card(nxvc_client *c,nxv_u64 tag,nxv_info *out) {
    int r;
    if(!out)return NXV_ARGUMENT;
    memset(out,0,sizeof(*out));r=readable(c,tag);if(r!=NXV_OK)return r;
    out->image_bytes=u32(c->card);out->cluster_bytes=u32(c->card+4);out->structural_free_clusters=u32(c->card+8);
    out->sdk_model_free_clusters=u32(c->card+12);out->allocation_window_clusters=u32(c->card+16);out->save_count=c->expected;
    return NXV_OK;
}
int nxvc_save(nxvc_client *c,nxv_u64 tag,nxv_u32 index,unsigned char out[NXVW_SAVE_BYTES]) {
    int r;if(!out)return NXV_ARGUMENT;memset(out,0,NXVW_SAVE_BYTES);
    r=readable(c,tag);if(r!=NXV_OK)return r;if(index>=c->expected)return NXV_END;
    memcpy(out,c->rows[index],NXVW_SAVE_BYTES);return NXV_OK;
}
int nxvc_request(nxvc_client *c,nxv_u64 tag,unsigned int opcode,nxv_u32 index,nxv_u32 *request) {
    int r;if(!request)return NXV_ARGUMENT;*request=0;r=readable(c,tag);if(r!=NXV_OK)return r;
    if(c->state!=NXVC_IDLE)return NXV_LIMIT;
    if((opcode!=NXVW_GET_INFO && opcode!=NXVW_GET_ICON) || index>=c->expected)return NXV_ARGUMENT;
    if(c->serial==0xffffffffu)return NXV_LIMIT;
    ++c->serial;c->opcode=opcode;c->index=index;c->tx_used=0;c->state=NXVC_WAITING;c->fresh=0;
    memset(c->command,0,sizeof(c->command));put32(c->command,NXVW_COMMAND_MAGIC);put32(c->command+4,1);
    put32(c->command+8,opcode);put32(c->command+12,c->serial);put32(c->command+16,index);
    *request=c->serial;return NXV_MORE;
}
int nxvc_result(nxvc_client *c,nxv_u64 tag,nxvw_frame *out,const unsigned char **payload) {
    int r;if(!out || !payload)return NXV_ARGUMENT;memset(out,0,sizeof(*out));*payload=0;
    r=readable(c,tag);if(r!=NXV_OK)return r;if(c->state!=NXVC_RESULT)return NXV_NOT_READY;
    *out=c->result;*payload=c->payload;return NXV_OK;
}
int nxvc_consume(nxvc_client *c,nxv_u64 tag,nxv_u32 serial) {
    int r=readable(c,tag);if(r!=NXV_OK)return r;
    if(c->state!=NXVC_RESULT || serial!=c->result.request)return NXV_STALE;
    c->state=NXVC_IDLE;memset(&c->result,0,sizeof(c->result));return NXV_OK;
}
int nxvc_state(const nxvc_client *c,int *status,int *exit_status) {
    if(!c || !status || !exit_status)return NXV_ARGUMENT;
    *status=c->status;*exit_status=c->exit_status;return c->state;
}
