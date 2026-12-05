/* Host tests for the portable raw8 reader; fixtures independently inspected in 0B/0C. */
#include "nexus_vmc.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned char *data; unsigned int size, calls, step_calls, max_step_calls;
    int stale, canceled, fault, change_after_read, cancel_after_read;
} host;
static nxv_workspace work;
static nxv_workspace second_work;
static unsigned char original[NXV_IMAGE_BYTES], empty[NXV_IMAGE_BYTES], mutated[NXV_IMAGE_BYTES];
static unsigned int groups, peak_step_reads;
static int read_at(void *arg,nxv_u64 at,void *buffer,nxv_u32 bytes) {
    host *h=(host *)arg;
    assert(bytes<=4096 && at<=h->size && bytes<=h->size-at);
    ++h->calls; ++h->step_calls;
    memcpy(buffer,h->data+(size_t)at,bytes);
    if(h->change_after_read) h->stale=1;
    if(h->cancel_after_read) h->canceled=1;
    if(h->fault) return (int)bytes-1;
    return (int)bytes;
}
static int unchanged(void *arg) { host *h=(host *)arg; return h->stale?0:1; }
static int canceled(void *arg) { return ((host *)arg)->canceled; }
static nxv_card *begin(host *h,unsigned char *data,nxv_u64 tag) {
    nxv_source source; nxv_card *c=0;
    memset(h,0,sizeof(*h)); h->data=data; h->size=NXV_IMAGE_BYTES;
    source.context=h; source.bytes=NXV_IMAGE_BYTES; source.read=read_at;
    source.unchanged=unchanged; source.canceled=canceled;
    assert(nxv_begin(&work,&source,tag,&c)==NXV_MORE); assert(c);
    return c;
}
static int finish(nxv_card *c,host *h) {
    unsigned int ticks=0; int result;
    do {
        h->step_calls=0; result=nxv_step(c,8);
        assert(h->step_calls<=64);
        if(h->step_calls>h->max_step_calls) h->max_step_calls=h->step_calls;
        if(h->step_calls>peak_step_reads) peak_step_reads=h->step_calls;
        assert(++ticks<17000);
    } while(result==NXV_MORE);
    return result;
}
static void put32(unsigned char *p,unsigned int n) { p[0]=(unsigned char)n; p[1]=(unsigned char)(n>>8); p[2]=(unsigned char)(n>>16); p[3]=(unsigned char)(n>>24); }
static void bad_word(unsigned int at,unsigned int value,int status) {
    host h; nxv_card *c;
    memcpy(mutated,original,sizeof(mutated)); put32(mutated+at,value);
    c=begin(&h,mutated,41); assert(finish(c,&h)==status);
    { nxv_info info; assert(nxv_get_info(c,&info)==status); assert(!info.save_count); }
    ++groups;
}
static void load_fixture(const char *path,unsigned char *data) {
    FILE *f=fopen(path,"rb"); assert(f);
    assert(fread(data,1,NXV_IMAGE_BYTES,f)==NXV_IMAGE_BYTES && fgetc(f)==EOF); assert(fclose(f)==0);
}
/* Independent, fixed-geometry encodings for exact capacity/depth boundaries.
 * They are disposable memory variants, never a card-writing API. */
static unsigned char *cluster(unsigned int n) { assert(n<8135); return mutated+(41+n)*1024; }
static void fat(unsigned int n,unsigned int v) { assert(n<8192); put32(mutated+9*1024+n*4,v); }
static void reset_card(void) {
    unsigned int i;
    memcpy(mutated,empty,sizeof(mutated)); memset(cluster(0),0,8135*1024);
    for(i=0;i<8192;i++) fat(i,0x7fffffffu);
}
static void entry(unsigned char *p,const char *name,unsigned int length,unsigned int first,unsigned int index) {
    size_t n=strlen(name); assert(n<=32); memset(p,0,512);
    p[0]=0x27; p[1]=0x84; put32(p+4,length); put32(p+16,first); put32(p+20,index);
    memcpy(p+64,name,n);
}
static void save_boundary(unsigned int saves,int expected) {
    unsigned int i,count=saves+2,roots=(count+1)/2; host h; nxv_card *c; nxv_info info;
    reset_card();
    for(i=0;i<roots;i++) fat(i,i+1==roots?0xffffffffu:0x80000000u|(i+1));
    entry(cluster(0),".",count,0,0); entry(cluster(0)+512,"..",2,0,0);
    for(i=0;i<saves;i++) {
        char name[33]; unsigned int row=i+2,first=roots+i;
        assert(snprintf(name,sizeof(name),"TEST%03u",i)>0);
        entry(cluster(row/2)+(row%2)*512,name,2,first,0);
        entry(cluster(first),".",0,0,row); entry(cluster(first)+512,"..",0,0,0);
        fat(first,0xffffffffu);
    }
    c=begin(&h,mutated,100+saves); assert(finish(c,&h)==expected);
    if(expected==NXV_OK) assert(nxv_get_info(c,&info)==NXV_OK && info.save_count==saves);
    ++groups;
}
static void depth_boundary(unsigned int depth,int expected) {
    unsigned int i; host h; nxv_card *c;
    reset_card();
    for(i=0;i<depth;i++) {
        unsigned int first=i*2,count=i+1==depth?2u:3u;
        fat(first,count==2?0xffffffffu:0x80000000u|(first+1));
        if(count==3) fat(first+1,0xffffffffu);
        entry(cluster(first),".",i?0:count,i?(i-1)*2:0,i?2u:0u);
        entry(cluster(first)+512,"..",0,i?(i-1)*2:0,0);
        if(count==3) entry(cluster(first+1),"SUB",i+2==depth?2u:3u,first+2,0);
    }
    c=begin(&h,mutated,500+depth); assert(finish(c,&h)==expected); ++groups;
}
static void fixed_card(const char *path) {
    host h={0}; nxv_card *c=0; nxv_info info; nxv_save save;
    unsigned char *card=malloc(NXV_IMAGE64_BYTES);
    FILE *f=fopen(path,"rb");
    nxv_source source={&h,NXV_IMAGE64_BYTES,read_at,unchanged,canceled};
    assert(card && f && fread(card,1,NXV_IMAGE64_BYTES,f)==NXV_IMAGE64_BYTES && fgetc(f)==EOF);
    assert(fclose(f)==0);
    h.data=card; h.size=NXV_IMAGE64_BYTES;
    assert(nxv_begin(&work,&source,700,&c)==NXV_MORE && finish(c,&h)==NXV_OK);
    assert(nxv_get_info(c,&info)==NXV_OK && info.image_bytes==NXV_IMAGE64_BYTES);
    assert(!info.save_count && info.structural_free_clusters==65254 && info.sdk_model_free_clusters==65000);

    /* One save above the old 16-bit directory token range. */
    put32(card+9*1024,0x80009c40u);
    put32(card+9*1024+40000*4,0xffffffffu);
    put32(card+9*1024+40001*4,0xffffffffu);
    entry(card+265*1024,".",3,0,0);
    entry(card+(265+40000)*1024,"NEXUS-TEST",2,40001,0);
    entry(card+(265+40001)*1024,".",0,0,2);
    entry(card+(265+40001)*1024+512,"..",0,0,0);
    assert(nxv_begin(&work,&source,701,&c)==NXV_MORE && finish(c,&h)==NXV_OK);
    assert(nxv_get_save(c,0,&save)==NXV_OK && !strcmp(save.entry.name,"NEXUS-TEST"));
    assert(nxv_get_info(c,&info)==NXV_OK && info.save_count==1 && info.structural_free_clusters==65252);
    entry(card+265*1024,".",4,0,0);
    entry(card+(265+40000)*1024+512,"NEXUS-TEST",2,40001,0);
    assert(nxv_begin(&work,&source,702,&c)==NXV_MORE && finish(c,&h)==NXV_CORRUPT);
    nxv_close(c);
    free(card);
    ++groups;
}

static int write_at(void *arg,nxv_u64 offset,const void *data,nxv_u32 bytes) {
    host *h=arg;
    if(offset>h->size || bytes>h->size-offset)return -1;
    memcpy(h->data+(size_t)offset,data,bytes);
    return 0;
}
static nxv_card *open_edit(nxv_workspace *workspace,host *h,nxv_u64 tag) {
    nxv_source source={h,h->size,read_at,unchanged,canceled};
    nxv_card *card;
    assert(nxv_begin(workspace,&source,tag,&card)==NXV_MORE && finish(card,h)==NXV_OK);
    return card;
}
static void blank_ps1(unsigned char *data) {
    unsigned int i;
    memset(data,0,NXV_PS1_IMAGE_BYTES);
    data[0]='M'; data[1]='C'; data[127]='M'^'C';
    for(i=1;i<16;++i) {
        unsigned char *row=data+i*128;
        row[0]=0xa0;row[8]=row[9]=0xff;row[127]=0xa0;
    }
}
static void ps1_row(unsigned char *data,unsigned slot,unsigned status,unsigned next) {
    unsigned int i;
    unsigned char *row=data+(slot+1)*128;
    memset(row,0,128);
    row[0]=(unsigned char)status;
    row[8]=(unsigned char)next;row[9]=(unsigned char)(next>>8);
    if(status==0x51) {put32(row+4,16384);memcpy(row+10,"NEXUS-PS1",9);}
    for(i=0;i<127;++i)row[127]^=row[i];
}
static void edit_cards(int ps1) {
    const char *name=ps1?"NEXUS-PS1":"NEXUS-VMC-TEST01";
    unsigned int size=ps1?NXV_PS1_IMAGE_BYTES:NXV_IMAGE_BYTES;
    host first={0}, second={0};
    nxv_card *a,*b;
    nxv_save save;
    nxv_info info;
    static unsigned char destination[NXV_IMAGE_BYTES];
    first.data=mutated; second.data=destination;first.size=second.size=size;
    if(ps1) {
        blank_ps1(mutated);blank_ps1(destination);
        ps1_row(mutated,3,0x51,7);ps1_row(mutated,7,0x53,0xffff);
        memcpy(mutated+4*NXV_PS1_BLOCK_BYTES,"SC\0\0Nexus PS1 Test",18);
        memset(mutated+8*NXV_PS1_BLOCK_BYTES,0x25,NXV_PS1_BLOCK_BYTES);
    } else {
        memcpy(mutated,original,size);memcpy(destination,empty,size);
    }
    a=open_edit(&work,&first,800);b=open_edit(&second_work,&second,801);
    assert(nxv_edit_save(a,".",write_at,NULL,NULL,NXV_SAVE_DELETE)==NXV_END);
    assert(nxv_edit_save(a,name,write_at,b,write_at,NXV_SAVE_COPY)==NXV_OK);
    b=open_edit(&second_work,&second,802);
    assert(nxv_get_save(b,0,&save)==NXV_OK && !strcmp(save.entry.name,name));
    if(ps1) {
        unsigned char title[65];
        assert(nxv_ps1_title(b,save.reference,title)==NXV_OK && !strcmp((char *)title,"Nexus PS1 Test"));
        assert(destination[2*NXV_PS1_BLOCK_BYTES]==0x25);
    }
    assert(nxv_edit_save(a,name,write_at,b,write_at,NXV_SAVE_MOVE)==NXV_STALE);
    assert(nxv_edit_save(b,name,write_at,NULL,NULL,NXV_SAVE_DELETE)==NXV_OK);
    b=open_edit(&second_work,&second,803);
    assert(nxv_get_info(b,&info)==NXV_OK && !info.save_count);
    assert(nxv_edit_save(a,name,write_at,b,write_at,NXV_SAVE_MOVE)==NXV_OK);
    a=open_edit(&work,&first,804);b=open_edit(&second_work,&second,805);
    assert(nxv_get_info(a,&info)==NXV_OK && !info.save_count);
    assert(nxv_get_save(b,0,&save)==NXV_OK && !strcmp(save.entry.name,name));
    ++groups;
}
int main(int argc,char **argv) {
    host h; nxv_card *c; nxv_info info; nxv_save save; nxv_entry file;
    nxv_file_ref ref, data_ref, refs[4]; nxv_save_ref old_save;
    nxv_u32 cursor,n; unsigned int i,files=0; int r;
    unsigned char output[4096]; nxv_source source;
    assert(argc==3 || argc==4); load_fixture(argv[1],empty); load_fixture(argv[2],original);
    assert(nxv_workspace_bytes()<=NXV_WORKSPACE);
    c=begin(&h,empty,1); assert(nxv_get_info(c,&info)==NXV_NOT_READY);
    assert(nxv_step(c,0)==NXV_ARGUMENT && nxv_step(c,9)==NXV_ARGUMENT);
    assert(finish(c,&h)==NXV_OK); assert(nxv_get_info(c,&info)==NXV_OK);
    assert(info.save_count==0 && info.structural_free_clusters==8134 && info.sdk_model_free_clusters==8000);
    assert(nxv_get_save(c,0,&save)==NXV_END); ++groups;
    c=begin(&h,original,2); assert(finish(c,&h)==NXV_OK);
    assert(nxv_get_info(c,&info)==NXV_OK && info.save_count==1);
    assert(info.structural_free_clusters==8125 && info.sdk_model_free_clusters==7991);
    assert(nxv_get_save(c,0,&save)==NXV_OK && !strcmp(save.entry.name,"NEXUS-VMC-TEST01"));
    assert(save.file_count==3 && save.allocated_clusters==8 && save.logical_bytes==3512);
    old_save=save.reference; ++groups;
    cursor=0; memset(&data_ref,0,sizeof(data_ref));
    while((r=nxv_next_file(c,save.reference,&cursor,&file,&ref))!=NXV_END) {
        if(r==NXV_MORE) continue;
        assert(r==NXV_OK && !file.directory); ++files;
        assert(file.created[4]==24 && file.created[5]==11 && file.created[6]==0xea && file.created[7]==7);
        if(!strcmp(file.name,"DATA.BIN")) { data_ref=ref; assert(file.length==2500); }
        else {
            assert(nxv_read_file(c,ref,0,output,sizeof(output),&n)==NXV_OK && n==file.length);
            if(!strcmp(file.name,"icon.sys")) { assert(n==964 && !memcmp(output,"PS2D",4)); assert(!strcmp((char *)output+192,"Nexus Synthetic Save")); }
            else { assert(!strcmp(file.name,"NOTE.TXT")); assert(!memcmp(output,"Synthetic Nexus",15)); }
            assert(nxv_close_file(c,ref)==NXV_OK);
        }
    }
    assert(files==3 && data_ref.session==2); ++groups;
    for(i=0;i<2500;i+=113) {
        nxv_u32 j;
        assert(nxv_read_file(c,data_ref,i,output,333,&n)==NXV_OK);
        assert(n==((2500-i)<333?(2500-i):333));
        for(j=0;j<n;j++) assert(output[j]==(unsigned char)(((i+j)*37+11)%256));
    }
    assert(nxv_read_file(c,data_ref,2500,output,1,&n)==NXV_OK && n==0);
    assert(nxv_read_file(c,data_ref,2501,output,1,&n)==NXV_ARGUMENT);
    assert(nxv_read_file(c,data_ref,0,output,4097,&n)==NXV_ARGUMENT);
    assert(nxv_close_file(c,data_ref)==NXV_OK);
    assert(nxv_read_file(c,data_ref,0,output,1,&n)==NXV_STALE); ++groups;
    for(i=0;i<4;i++) { cursor=2; assert(nxv_next_file(c,save.reference,&cursor,&file,&refs[i])==NXV_OK); }
    cursor=2; assert(nxv_next_file(c,save.reference,&cursor,&file,&ref)==NXV_LIMIT && cursor==2);
    for(i=0;i<4;i++) assert(nxv_close_file(c,refs[i])==NXV_OK);
    assert(nxv_next_file(c,save.reference,&cursor,&file,&ref)==NXV_OK);
    assert(nxv_close_file(c,refs[0])==NXV_STALE); ++groups;
    h.stale=1; assert(nxv_get_info(c,&info)==NXV_STALE && !info.save_count);
    assert(nxv_step(c,1)==NXV_STALE); ++groups;
    c=begin(&h,original,3); assert(finish(c,&h)==NXV_OK);
    cursor=0; assert(nxv_next_file(c,old_save,&cursor,&file,&ref)==NXV_STALE);
    nxv_cancel(c); assert(nxv_get_save(c,0,&save)==NXV_CANCELED);
    assert(nxv_step(c,1)==NXV_CANCELED); nxv_close(c); ++groups;
    c=begin(&h,original,4); h.fault=1; assert(nxv_step(c,1)==NXV_IO); ++groups;
    c=begin(&h,original,5); h.change_after_read=1; assert(nxv_step(c,1)==NXV_STALE); ++groups;
    c=begin(&h,original,6); h.cancel_after_read=1; assert(nxv_step(c,1)==NXV_CANCELED); ++groups;
    c=begin(&h,original,7); assert(nxv_step(c,8)==NXV_MORE); h.canceled=1;
    assert(nxv_step(c,1)==NXV_CANCELED); ++groups;
    c=begin(&h,original,8); assert(finish(c,&h)==NXV_OK); assert(nxv_get_save(c,0,&save)==NXV_OK);
    cursor=2; assert(nxv_next_file(c,save.reference,&cursor,&file,&ref)==NXV_OK);
    h.change_after_read=1;
    /* Force a cache miss at the payload; native cache holds metadata after validation. */
    r=nxv_read_file(c,ref,1020,output,1024,&n); assert(r==NXV_STALE && n==0);
    for(i=0;i<1024;i++) assert(output[i]==0);
    ++groups;
    memset(&source,0,sizeof(source)); source.context=&h; source.bytes=NXV_IMAGE_BYTES+1;
    source.read=read_at; source.unchanged=unchanged;
    assert(nxv_begin(&work,&source,9,&c)==NXV_UNSUPPORTED); ++groups;
    bad_word(0,0,NXV_CORRUPT);
    bad_word(28,0,NXV_UNSUPPORTED);
    bad_word(40,0x00020210,NXV_UNSUPPORTED); /* non-512 page size */
    bad_word(52,0xffffffffu,NXV_CORRUPT);
    bad_word(80,0,NXV_CORRUPT);
    bad_word(8*1024+4,9,NXV_CORRUPT); /* FAT alias */
    bad_word(208,0,NXV_UNSUPPORTED); /* bad-block profile */
    bad_word(9*1024+23*4,0x80000000u,NXV_CORRUPT); /* root cycle */
    bad_word(9*1024+7*4,0xffffffffu,NXV_CORRUPT); /* short payload */
    bad_word(9*1024+7*4,0x80001fc7u,NXV_CORRUPT); /* out-of-range next */
    bad_word(9*1024+15*4,0x80000012u,NXV_CORRUPT); /* excess/cross-linked payload */
    bad_word(9*1024+100*4,0xffffffffu,NXV_CORRUPT); /* orphan allocation */
    bad_word((41+23)*1024+4,513,NXV_LIMIT); /* too many save dir entries */
    bad_word((41+2)*1024+20,99,NXV_CORRUPT); /* dot locator */
    memcpy(mutated,original,sizeof(mutated));
    memcpy(mutated+(41+5)*1024+512+64,"DATA.BIN",9);
    mutated[(41+5)*1024+512+64+10]=1; /* padding must not hide duplicate */
    c=begin(&h,mutated,42); assert(finish(c,&h)==NXV_CORRUPT); ++groups;
    save_boundary(256,NXV_OK); save_boundary(257,NXV_LIMIT);
    depth_boundary(8,NXV_OK); depth_boundary(9,NXV_LIMIT);
    reset_card();
    for(i=0;i<256;i++) fat(i,i==255?0xffffffffu:0x80000000u|(i+1));
    entry(cluster(0),".",512,0,0); entry(cluster(0)+512,"..",2,0,0);
    c=begin(&h,mutated,600); assert(finish(c,&h)==NXV_OK); ++groups;
    put32(cluster(0)+4,513);
    c=begin(&h,mutated,601); assert(finish(c,&h)==NXV_LIMIT); ++groups;
    memcpy(mutated,original,sizeof(mutated));
    memset(mutated+(41+23)*1024+64,'A',32);
    c=begin(&h,mutated,602); assert(finish(c,&h)==NXV_OK);
    assert(nxv_get_save(c,0,&save)==NXV_OK && strlen(save.entry.name)==32); ++groups;
    if(argc==4)fixed_card(argv[3]);
    edit_cards(0);edit_cards(1);
    printf("{\"groups\":%u,\"workspace_bytes\":%lu,\"populated_files\":3,\"source_writes\":0,\"peak_step_reads\":%u}\n",groups,(unsigned long)nxv_workspace_bytes(),peak_step_reads);
    return 0;
}
