/* SPDX-License-Identifier: MIT */
#include "nexus_library.h"
#include "nexus_game_bootstrap.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv)
{
    struct nx_launch_request r={0};struct nx_game_target t;char out[177],settings[7],uri[40];uint64_t id;
    if(argc==4) {
        assert(nx_game_handoff(argv[1],&t,settings)&&t.usb&&!strcmp(t.game_id,argv[3]));
        assert(!strcmp(t.iso,argv[2])&&!strcmp(settings,"NX1000"));
        return 0;
    }
    r.version=1;r.record_id=1;r.size=UINT64_C(4698767360);r.volume.serial=0x12345678;
    r.volume.exfat_offset=UINT64_C(8623489024);r.volume.volume_bytes=64*1024*1024;r.modified_token=0x112233445566;
    strcpy(r.game_id,"SLUS_207.18");strcpy(r.relative_path,"DVD/Sonic Heroes.iso");
    assert(nx_library_token(&r,"NX4101",out));
    assert(nx_game_handoff(out,&t,settings)&&!strcmp(settings,"NX4101"));
    assert(t.bytes==r.size&&t.volume_serial==r.volume.serial&&t.volume_offset==r.volume.exfat_offset&&
        t.volume_bytes==r.volume.volume_bytes&&t.modified_token==r.modified_token);
    assert(!strcmp(t.iso,"ata0:/DVD/Sonic Heroes.iso")&&t.media==NX_GAME_MEDIA_DVD);
    strcpy(r.relative_path,"CD/Another.iso");strcpy(r.game_id,"SCUS_973.99");r.size=65536;
    assert(nx_library_token(&r,"NX1000",out)&&nx_game_handoff(out,&t,settings)&&t.media==NX_GAME_MEDIA_CD);
    strcpy(r.relative_path,"cD/Another.iso");
    assert(nx_library_token(&r,"NX1000",out)&&nx_game_handoff(out,&t,settings)&&t.media==NX_GAME_MEDIA_CD);
    assert(!strcmp(t.iso,"ata0:/cD/Another.iso"));
    strcpy(r.relative_path,"dVd/Another.iso");
    assert(nx_library_token(&r,"NX2000",out)&&nx_game_handoff(out,&t,settings)&&t.media==NX_GAME_MEDIA_DVD);
    assert(!strcmp(t.iso,"ata0:/dVd/Another.iso"));
    strcpy(r.relative_path,"dVd-extra/Another.iso");
    assert(!nx_library_token(&r,"NX1000",out));
    assert(!nx_game_handoff("NXL2|NX1000|SCUS_973.99|10000|1|1|1|1|cD2/other.iso",&t,settings));
    assert(nx_library_uri(UINT64_MAX,uri)&&nx_library_id(uri,&id)&&id==UINT64_MAX);
    assert(!nx_library_id("pfs:/PP.NEXUS.L0000000000000000",&id));
    assert(!nx_library_id("pfs:/PP.NEXUS.L0000000000000001;bad",&id));
    memset(r.relative_path,'a',sizeof(r.relative_path));strcpy(r.relative_path,"DVD/");
    memset(r.relative_path+4,'x',171);strcpy(r.relative_path+175,".iso");
    assert(!nx_library_token(&r,"NX1000",out)&&!out[0]);
    assert(!nx_game_handoff("NXL2|NX1000|SCUS_973.99|10000|1|1|1|1|DVD/../other.iso",&t,settings));
    assert(!nx_game_handoff("NXL2|NX1000|SCUS_973.99|10000|100000000|1|1|1|DVD/other.iso",&t,settings));
    puts("Nexus launch envelope: title/settings/source binding, CD/DVD, >4 GiB and bounds pass.");return 0;
}
