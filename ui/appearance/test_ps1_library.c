#define NEXUS_PS1_PREVIEW 1
#define NEXUS_LIBRARY_PREVIEW 1
#define NEXUS_OPL_PREVIEW 1
#define main baseline_options_test
#include "test_list_options.c"
#undef main

int main(void)
{
    int *memory=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    assert(memory!=MAP_FAILED&&(uintptr_t)memory<=UINT32_MAX);
    main_amx=memory+64;memory[64]=(int)(uintptr_t)memory;memory[65]=77;
    initialize();view.library_page=1;view.ordered_options=1;view.script=main_amx;
    int *amx=main_amx;amx[AMX_STACK]=8192;amx[AMX_STACK_TOP]=sizeof(cells);amx[AMX_CIP]=0x1426c;
    const char *record="pfs:/PP.NEXUS.P000000000000000a";
    literal(cells+2048,record);
    boot_path="hdd0:PP.NEXUS.PSX:PATINFO";boot_type=2;
    library_receipt="NXL2|wrong platform";
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==-7&&!library_launch.armed);
    library_receipt="NXP1|test handoff";
    expected_boot_token=library_receipt;library_des_size=24;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==2&&library_launch.armed);
    amx[AMX_CIP]=0x1490c;
    assert(collection_sonic_commit(amx,(int[]){4,3})==17&&boot_count==4&&boot_slot_writes==1);
    library_receipt="NXP2|test shared handoff";
    expected_boot_token=library_receipt;
    amx[AMX_CIP]=0x1426c;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==2&&library_launch.armed);
    library_receipt="NXP4|test physical-card handoff";
    expected_boot_token=library_receipt;
    amx[AMX_CIP]=0x1426c;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==2&&library_launch.armed);
    amx[AMX_CIP]=0x1426c;library_worker_result=1;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==-7&&!library_launch.armed);
    library_worker_result=0;
    literal(cells+2048,JACKET_REFRESH_URI);
    assert(collection_xml_load(amx,(int[]){16,8192,0,0,0})==73&&library_refresh_calls==1);
    assert(ps1_refresh_calls==1&&jacket_refresh_calls==1&&!collection_jacket_refresh_status);
    library_worker_result=1;
    assert(collection_xml_load(amx,(int[]){16,8192,0,0,0})==73);
    assert(ps1_refresh_calls==2&&jacket_refresh_calls==1&&collection_jacket_refresh_status==REFRESH_PS2_FAILED);
    assert(strstr(refresh_error(collection_jacket_refresh_status),"PS2"));
    library_worker_result=0;ps1_refresh_result=1;
    assert(collection_xml_load(amx,(int[]){16,8192,0,0,0})==73&&collection_jacket_refresh_status==REFRESH_PS1_FAILED);
    ps1_refresh_result=0;
    assert(collection_xml_load(amx,(int[]){16,8192,0,0,0})==73&&!collection_jacket_refresh_status);
    literal(options.url,record);options.available=1;
    char settings[SETTINGS_PATH_BYTES],uri[80];
    assert(!settings_path(options.url,settings));
    assert(settings_ps1_card_path(options.url,settings));
    assert(!strcmp(settings,"/opt0/bn/nexus/library/ps1/card-000000000000000a"));
    options.has_settings=1;
    assert(!options_unavailable(OPTION_SETTINGS));
    assert(options_unavailable(OPTION_NAVIGATOR)&&options_unavailable(OPTION_DELETE));
    jacket_exists=1;
    const char *resource="file:/opt0/bn/nexus/library/ps1/art/000000000000000a";
    const char *cover="file:/opt0/bn/nexus/library/ps1/art/000000000000000a/jkt_001.png";
    assert(jacket_uri(resource,0,uri)&&!strcmp(uri,cover));
    assert(jacket_uri(cover,1,uri)&&!strcmp(uri,cover));
    assert(!ps1_jacket_path("file:/opt0/bn/nexus/library/ps1/art/../jkt_001.png",1));
    munmap(memory,4096);
    puts("PS1 dashboard refresh, selected handoff, incompatible receipt, options and jacket routing passed.");
}
