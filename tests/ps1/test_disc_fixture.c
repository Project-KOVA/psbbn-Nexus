/* SPDX-License-Identifier: MIT. Check the real fixture against the pinned
 * upstream ABI, starting from the exact receipt published by the worker. */
#include "nexus_ps1.h"
#include "psxcore_discset.h"
#include "psxcore_boot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t read_file(const char *path,void *data,size_t capacity,int exact_file)
{
    FILE *file=fopen(path,"rb");
    size_t bytes;
    assert(file);
    bytes=fread(data,1,capacity,file);
    assert(!ferror(file) && (!exact_file || fgetc(file)==EOF));
    assert(fclose(file)==0);
    return bytes;
}

int main(int argc,char **argv)
{
    NpFileDiscSet set;
    struct nx_ps1_request request;
    struct nx_ps1_arguments args;
    char token[NX_PS1_TOKEN_BYTES],cards[2][NP_FILE_PATH_BYTES]={{0}};
    char selected[NP_FILE_PATH_BYTES],slot[]="/disc/disc0";
    unsigned char sha[32],binding[32],header[2048];
    size_t bytes;
    unsigned i;
    assert(argc>=5 && argc<=7);
    bytes=read_file(argv[1],token,sizeof(token),1);
    assert(bytes && token[bytes-1]==0 && nx_ps1_token_decode(token,&request));
    assert(nx_ps1_arguments_build(&request,&args) && args.argc==17);
    assert(read_file(argv[2],&set,sizeof(set),1)==sizeof(set));
    np_boot_sha256(&set,sizeof(set),sha);
    assert(!memcmp(sha,request.set_sha256,32));
    strcpy(cards[0],args.cards[0]);strcpy(cards[1],args.cards[1]);
    np_file_disc_save_binding(cards,NP_FILE_BACKEND_ATA,0,request.volume_id,binding);
    assert(set.count==(unsigned)argc-3 && !np_file_disc_set_check(&set,sizeof(set),args.file+6,request.volume_id,binding));
    for(i=0;i<set.count;++i){
        const NpFileDiscEntry *entry=np_file_disc_entry(&set,i);
        slot[10]=(char)('0'+i);
        assert(entry && !np_file_disc_set_route(&set,0,slot,cards,selected,sizeof(selected)));
        assert(!strcmp(selected,entry->path));
        assert(read_file(argv[3+(set.initial+i)%set.count],header,sizeof(header),0)==sizeof(header));
        assert(!np_file_disc_entry_check(entry,header,sizeof(header)));
    }
    binding[0]^=1;
    assert(np_file_disc_set_check(&set,sizeof(set),args.file+6,request.volume_id,binding));
    puts("Worker receipt, descriptor identity, upstream disc routes and card binding passed.");
    return 0;
}
