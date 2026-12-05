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
    initialize();view.library_page=1;view.script=main_amx;
    int *amx=main_amx;amx[AMX_STACK]=8192;amx[AMX_STACK_TOP]=sizeof(cells);amx[AMX_CIP]=0x1426c;
    literal(cells+2048,"pfs:/PP.NEXUS.L000000000000000a");
    boot_path="hdd0:PP.NEXUS.RUNTIME:PATINFO";boot_type=2;
    expected_library_settings="NX2000";
    library_receipt="NXL2|NX2000|SLUS_207.18|118114800|12345678|202000000|4000000|1|DVD/Sonic.iso";
    expected_boot_token=library_receipt;library_des_size=80;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==2&&library_launch.armed);
    assert(!strcmp(last_title_path,"/opt0/bn/nexus/game-settings/PP.NEXUS.L000000000000000a"));
    amx[AMX_CIP]=0x1490c;
    assert(collection_sonic_commit(amx,(int[]){4,3})==17&&boot_count==4&&boot_slot_writes==1);
    amx[AMX_CIP]=0x1426c;library_worker_result=1;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==-7&&!library_launch.armed);
    library_worker_result=0;library_receipt=NULL;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==-7&&!library_launch.armed);
    library_receipt=expected_boot_token;
    assert(collection_sonic_path(amx,(int[]){12,8192,9000,9500})==2);
    amx[AMX_CIP]=0x1490c;library_des_fail=1;boot_count=0;
    assert(collection_sonic_commit(amx,(int[]){4,3})==-1&&!boot_count&&!library_launch.armed);
    literal(cells+2048,JACKET_REFRESH_URI);
    assert(collection_xml_load(amx,(int[]){16,8192,0,0,0})==73&&library_refresh_calls==1);
    literal(options.url,"pfs:/PP.NEXUS.L000000000000000a");
    view.ordered_options=1;options.available=1;
    assert(options_unavailable(OPTION_NAVIGATOR)&&options_unavailable(OPTION_DELETE));
    munmap(memory,4096);
    puts("Nexus X bridge: per-record settings, selected-file worker, shared runtime, bounded handoff and failure stop pass.");
}
