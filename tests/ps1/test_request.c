/* SPDX-License-Identifier: MIT. Synthetic files only, no game/firmware. */
#include "nexus_ps1_core.h"
#include "psxcore_hash.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void u32(unsigned char *p,uint32_t v)
{ unsigned i;for(i=0;i<4;++i)p[i]=(unsigned char)(v>>(8*i)); }
static void fixture(struct nx_ps1_request *r,unsigned char header[2048])
{
    NpSha1 hash;
    memset(r,0,sizeof(*r));memset(header,0,2048);
    header[0]=0x41;header[2]=0xa0;header[7]=1;header[8]=0x20;
    header[12]=0xa1;header[22]=0xa2;header[17]=1;header[28]=3;
    memcpy(header+0x400,"kHn",3);header[0x403]=0x20;
    u32(header+0x408,75);u32(header+0x40c,75);
    r->id=UINT64_C(0xfedcba9876543210);r->image_bytes=0x100000u+75u*2352u;
    r->modified_token=UINT64_C(0x123456780019);r->volume_offset=UINT64_C(0x200000000);
    r->volume_bytes=UINT64_C(0x4000000);r->volume_serial=0x89abcdef;
    memset(r->volume_id,0x55,16);strcpy(r->path,"POPS/Synthetic.VCD");
    np_sha1_init(&hash);np_sha1_update(&hash,header,2048);np_sha1_final(&hash,r->header_sha1);
}
static void actual(const struct nx_ps1_request *r,NpFileLaunchRequest *a)
{
    struct nx_ps1_arguments args;
    assert(nx_ps1_arguments_build(r,&args));np_file_launch_init(a);
    a->image_bytes=r->image_bytes;strcpy(a->disc_path,args.file+6);
    strcpy(a->cards[0],args.cards[0]);strcpy(a->cards[1],args.cards[1]);
    memcpy(a->header_sha1,r->header_sha1,20);memcpy(a->disc_volume,r->volume_id,16);
    memcpy(a->save_volume,r->volume_id,16);a->options.mode=NP_COMPAT_CUSTOM;
    a->options.enable=NP_FIX_LICENSE;a->options.disable=NP_FIX_CODE_VALIDATION;
}
int main(int argc,char **argv)
{
    struct nx_ps1_request r,decoded,changed;
    struct nx_ps1_arguments args;
    NpFileLaunchRequest prepared;
    NpVcdInfo info;
    unsigned char header[2048];char token[177],longtoken[177],nonterminated[177];unsigned i;
    fixture(&r,header);
    assert(!np_vcd_check(header,sizeof(header),r.image_bytes,&info) && info.sectors==75 && info.tracks==1);
    header[0x400]=0;assert(np_vcd_check(header,sizeof(header),r.image_bytes,NULL));header[0x400]='k';
    assert(np_vcd_check(header,0x40f,r.image_bytes,NULL));
    assert(np_vcd_check(header,sizeof(header),r.image_bytes+2352,NULL));
    assert(nx_ps1_token_encode(&r,token) && nx_ps1_token_decode(token,&decoded));
    assert(nx_ps1_selected_match(&r,&decoded));
    assert(argc==2);FILE *f=fopen(argv[1],"wb");assert(f);
    assert(fwrite(token,1,strlen(token),f)==strlen(token));assert(!fclose(f));
    assert(nx_ps1_arguments_build(&decoded,&args) && args.argc==15 && !args.argv[15]);
    assert(!strcmp(args.cards[0],"/POPS/CARDS/NX_fedcba9876543210/card0.vmc"));
    assert(!strcmp(args.file,"mass0:/POPS/Synthetic.VCD"));
    /* Identity changes must be detected on X. Native checks independently bind
       the observable subset after both storage phases. */
    changed=r;changed.modified_token++;assert(!nx_ps1_selected_match(&r,&changed));
    changed=r;changed.volume_offset+=512;assert(!nx_ps1_selected_match(&r,&changed));
    changed=r;changed.header_sha1[0]^=1;assert(!nx_ps1_selected_match(&r,&changed));
    actual(&r,&prepared);assert(!nx_ps1_native_guard(&r,&prepared));
    prepared.image_bytes+=2352;assert(nx_ps1_native_guard(&r,&prepared));
    actual(&r,&prepared);prepared.header_sha1[0]^=1;assert(nx_ps1_native_guard(&r,&prepared));
    actual(&r,&prepared);prepared.disc_volume[0]^=1;assert(nx_ps1_native_guard(&r,&prepared));
    actual(&r,&prepared);prepared.save_volume[0]^=1;assert(nx_ps1_native_guard(&r,&prepared));
    actual(&r,&prepared);prepared.cards[0][16]='a';assert(nx_ps1_native_guard(&r,&prepared));
    changed=r;changed.card_mode=NX_PS1_CARD_SHARED;
    assert(nx_ps1_token_encode(&changed,longtoken) && !strncmp(longtoken,"NXP2|",5));
    assert(nx_ps1_token_decode(longtoken,&decoded) && nx_ps1_selected_match(&changed,&decoded));
    assert(!nx_ps1_selected_match(&r,&decoded));
    actual(&decoded,&prepared);
    assert(!strcmp(prepared.cards[0],NX_PS1_SHARED_DIR "/card0.vmc"));
    assert(!strcmp(prepared.cards[1],NX_PS1_SHARED_DIR "/card1.vmc"));
    assert(!nx_ps1_native_guard(&changed,&prepared) && nx_ps1_native_guard(&r,&prepared));
    longtoken[3]='1';assert(!nx_ps1_token_decode(longtoken,&decoded));
    for(i=NX_PS1_CARD_PHYSICAL_READ;i<=NX_PS1_CARD_MODE_MAX;++i) {
        changed=r;changed.card_mode=i;
        assert(nx_ps1_token_encode(&changed,longtoken) && !strncmp(longtoken,"NXP4|",5));
        assert(nx_ps1_token_decode(longtoken,&decoded) && nx_ps1_selected_match(&changed,&decoded));
        assert(nx_ps1_arguments_build(&decoded,&args));
        actual(&decoded,&prepared);
        if(i & NX_PS1_CARD_PHYSICAL_WRITE) {
            assert(args.argc==16 && !args.argv[16] && !strcmp(args.argv[15],"--physical-card0-write"));
            assert(!strcmp(args.argv[7],"--card0") && !strcmp(args.argv[8],args.cards[0]));
            assert(!strcmp(args.argv[9],"--card1") && !strcmp(args.argv[10],args.cards[1]));
        } else {
            assert(args.argc==14 && !args.argv[14] && !strcmp(args.argv[7],"--physical-card0-readonly"));
            assert(!strcmp(args.argv[8],"--card1") && !strcmp(args.argv[9],args.cards[1]));
            strcpy(prepared.cards[0],"/POPS/CARDS/default/card0.vmc");
        }
        assert(!nx_ps1_native_guard(&decoded,&prepared));
        prepared.cards[1][16]='x';assert(nx_ps1_native_guard(&decoded,&prepared));
        longtoken[3]='2';assert(!nx_ps1_token_decode(longtoken,&decoded));
        memset(changed.set_sha256,0xab,32);
        if(i & NX_PS1_CARD_PHYSICAL_WRITE) {
            assert(nx_ps1_token_encode(&changed,longtoken) && !memcmp(longtoken,"NXP3|",5));
            assert(nx_ps1_token_decode(longtoken,&decoded) && decoded.card_mode==i);
            assert(nx_ps1_arguments_build(&decoded,&args) && args.argc==18 && !args.argv[18]);
            assert(!strcmp(args.argv[15],"--physical-card0-write") && !strcmp(args.argv[16],"--disc-set"));
        } else assert(!nx_ps1_token_encode(&changed,longtoken) && !nx_ps1_arguments_build(&changed,&args));
    }
    actual(&r,&prepared);prepared.disc.backend=NP_FILE_BACKEND_USB;assert(nx_ps1_native_guard(&r,&prepared));
    actual(&r,&prepared);prepared.options.disable=0;assert(nx_ps1_native_guard(&r,&prepared));
    changed=r;memset(changed.path+5,'a',57);strcpy(changed.path+62,".VCD");
    assert(nx_ps1_token_encode(&changed,longtoken) && strlen(longtoken)==176);
    assert(nx_ps1_token_decode(longtoken,&decoded));
    memset(changed.path,'a',sizeof(changed.path));assert(!nx_ps1_token_encode(&changed,longtoken) && !longtoken[0]);
    changed=r;strcpy(changed.path,"POPS/../Bad.VCD");assert(!nx_ps1_token_encode(&changed,longtoken));
    strcpy(changed.path,"POPS/Bad|name.VCD");assert(!nx_ps1_token_encode(&changed,longtoken));
    strcpy(changed.path,"POPS/Bad\300\200.VCD");assert(!nx_ps1_token_encode(&changed,longtoken));
    strcpy(changed.path,"POPS/\343\201\202.VCD");assert(nx_ps1_token_encode(&changed,longtoken));
    assert(nx_ps1_token_decode(longtoken,&decoded));
    changed=r;changed.volume_offset=UINT64_MAX-511;assert(!nx_ps1_token_encode(&changed,longtoken));
    changed=r;changed.image_bytes=0x80000000u;assert(!nx_ps1_token_encode(&changed,longtoken));
    memcpy(nonterminated,token,177);memset(nonterminated,'X',177);
    assert(!nx_ps1_token_decode(nonterminated,&decoded) && !decoded.id);
    /* Every single-character fixed-field corruption is rejected or changes the
       selected identity; noncanonical base64 aliases are never accepted. */
    for(i=0;i<110;++i) {
        memcpy(longtoken,token,strlen(token)+1);longtoken[i]='!';
        assert(!nx_ps1_token_decode(longtoken,&decoded));
    }
    memcpy(longtoken,token,strlen(token)+1);
    {const char *alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
     const char *p=strchr(alphabet,longtoken[106]);assert(p);longtoken[106]=p[1];}
    assert(!nx_ps1_token_decode(longtoken,&decoded));
    changed=r;changed.card_mode=NX_PS1_CARD_SHARED;
    memset(changed.path+5,'a',57);strcpy(changed.path+62,".VCD");
    memset(changed.set_sha256,0xab,32);
    assert(nx_ps1_token_encode(&changed,longtoken) && strlen(longtoken)==175);
    assert(!memcmp(longtoken,"NXP3|",5) && nx_ps1_token_decode(longtoken,&decoded));
    assert(!strcmp(decoded.path,changed.path) && decoded.id==changed.id);
    assert(!memcmp(decoded.set_sha256,changed.set_sha256,32));
    assert(nx_ps1_arguments_build(&decoded,&args) && args.argc==17 && args.argv[17]==NULL);
    assert(!strcmp(args.argv[15],"--disc-set") && !strcmp(args.cards[0],NX_PS1_SHARED_DIR "/card0.vmc"));
    assert(!strcmp(args.argv[16],"/POPS/NEXUS_DISCSETS/abababababababababababababababababababababababababababababababab.bin"));
    longtoken[113]='?';assert(!nx_ps1_token_decode(longtoken,&decoded));
    puts("PS1 VCD, standalone and disc-set tokens, selected-source and native guard checks passed.");
    return 0;
}
