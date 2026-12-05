/* One-shot selected-record validation through a fixed Nexus worker command.
 * No source scan runs here or at normal startup. */
#ifndef NEXUS_LIBRARY_PREVIEW
#define NEXUS_LIBRARY_PREVIEW 0
#endif
static struct { int armed; char token[177]; } library_launch;
static int library_cells(void *amx,int offset,char *out,unsigned capacity)
{
    unsigned top=word((unsigned char *)amx+AMX_STACK_TOP*4),n;
    int *cells,packed;
    if((offset&3)||(unsigned)offset>=top||top-(unsigned)offset<4)return 0;
    cells=address(amx,offset);if(!cells)return 0;
    packed=(unsigned)cells[0]>255;
    for(n=0;n<capacity&&(packed?n/4:n)<(top-(unsigned)offset)/4;n++) {
        unsigned c=packed?((unsigned)cells[n/4]>>(24-8*(n%4)))&255:(unsigned)cells[n];
        if(c>127)return 0;
        out[n]=(char)c;if(!c)return 1;
    }
    return 0;
}
static int library_selected(const char *uri)
{
    const char prefix[]="pfs:/PP.NEXUS.";
    unsigned i;int platform,nonzero=0;
    for(i=0;i<sizeof(prefix)-1;i++)if(uri[i]!=prefix[i])return 0;
    platform=uri[i++];
    if(platform!='L' && !(NEXUS_PS1_PREVIEW && platform=='P'))return 0;
    for(;i<sizeof(prefix)+16;i++) {
        char c=uri[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return 0;
        if(c!='0')nonzero=1;
    }
    return !uri[i] && nonzero ? platform : 0;
}
static const char *library_prepare_disc_launch(const char *uri, int platform,unsigned disc)
{
    char path[SETTINGS_PATH_BYTES],token[7],command[192];
    struct game_preferences preferences;
    int key[64],core,card;unsigned n=0;
    const char *worker,*receipt,*runtime;
    if(vmc_creation_pending())return 0;
    if(platform=='P') {
        worker="/opt0/bn/nexus/library/ps1/worker launch ";
        receipt="/opt0/bn/nexus/library/ps1/launch";
        runtime="pfs:/PP.NEXUS.PSX";
    } else {
        worker="/opt0/bn/nexus/library/worker launch ";
        receipt="/opt0/bn/nexus/library/launch";
        runtime="pfs:/PP.NEXUS.RUNTIME";
        literal(key,uri);
        if(!settings_path(key,path)||settings_save_pending(path)||!settings_load(path,&preferences))return 0;
        core=settings_effective_core(preferences.core,settings_default_core(),NEXUS_OPL_PREVIEW);
        card=preferences.card==CARD_DEFAULT?settings_default_card():preferences.card;
        if(!nx_sonic_encode(core==SETTINGS_CORE_OPL?(card==CARD_SHARED?'4':'2'):(card==CARD_SHARED?'3':'1'),
            core==SETTINGS_CORE_OPL?preferences.opl_display:preferences.display,
            (core==SETTINGS_CORE_OPL?preferences.opl_compatibility:preferences.compatibility) |
            settings_launch_preferences(preferences),token))return 0;
    }
    {
        const char *p=worker;while(*p)command[n++]=*p++;
        p=uri;while(*p)command[n++]=*p++;
        if(disc){
            if(platform!='P'||disc>4)return 0;
            command[n++]=' ';command[n++]='0'+disc;
        }
        if(platform=='L'){command[n++]=' ';p=token;while(*p)command[n++]=*p++;}
        command[n]=0;
    }
    if(guest_call(0x911ba0,command,0,0,0)!=0)return 0;
    {
        int count=read_title_state(receipt,(unsigned char *)library_launch.token,sizeof(library_launch.token));
        const char *prefix=platform=='P'?"NXP1|":"NXL2|";
        if(count<6||count>177||library_launch.token[count-1])return 0;
        if(platform=='P'&&library_launch.token[3]=='2')prefix="NXP2|";
        if(platform=='P'&&library_launch.token[3]=='3')prefix="NXP3|";
        if(platform=='P'&&library_launch.token[3]=='4')prefix="NXP4|";
        for(n=0;n<5;n++)if(library_launch.token[n]!=prefix[n])return 0;
        for(n=5;n<(unsigned)count-1;n++)if(!library_launch.token[n])return 0;
    }
    return runtime;
}
static const char *library_prepare_launch(const char *uri,int platform)
{
    return library_prepare_disc_launch(uri,platform,0);
}

static int library_launch_path(void *amx,const int *args,int *handled)
{
    char uri[64];
    int offset, *buffer, result, platform;
    *handled=0;
    if(!NEXUS_LIBRARY_PREVIEW||args[0]!=12||!view.library_page||amx!=view.script||
       next_instruction(amx)!=0x1426c||!library_cells(amx,args[1],uri,sizeof(uri)))return 0;
    platform=library_selected(uri);if(!platform)return 0;
    *handled=1;library_launch.armed=0;
    const char *runtime = library_prepare_launch(uri, platform);
    if (!runtime) return -7;
    if(!begin_scratch(amx,64,&offset,&buffer))return -7;
    literal(buffer,runtime);
    result=native(SONIC_BOOT_PATH,amx,(int[]){12,offset,args[2],args[3]});
    end_scratch(amx,offset);
    if(result==2)library_launch.armed=1;
    return result;
}

static void encode_boot_slot(int *buffer, const unsigned char *data, unsigned size,
                             const char *alphabet)
{
    unsigned bits = 0, kept = 0, used = 0;
    for (unsigned i = 0; i < size; ++i) {
        bits = (bits << 8) | data[i ^ 3];
        kept += 8;
        while (kept >= 6) {
            kept -= 6;
            buffer[used++] = alphabet[(bits >> kept) & 63];
        }
    }
    if (kept) buffer[used++] = alphabet[(bits << (6 - kept)) & 63];
    while (used % 4) buffer[used++] = '=';
    buffer[used] = 0;
}
static int library_commit(void *amx,const int *args,int *handled)
{
    unsigned char encrypted[185];int size,offset,*buffer;unsigned bytes=0;
    static const char alphabet[]="NOPQRSTUVWXYZABCDEFGHIJKLMnopqrstuvwxyzabcdefghijklm0123456789+/";
    *handled=library_launch.armed&&amx==view.script&&next_instruction(amx)==0x1490c;
    if(!*handled)return 0;
    library_launch.armed=0;
    if(args[0]!=4||args[1]!=3)return -1;
    while(bytes<sizeof(library_launch.token)&&library_launch.token[bytes])bytes++;
    if(!bytes||bytes>176)return -1;
    size=guest_call(SONIC_BOOT_DES,library_launch.token,(uintptr_t)encrypted,0,0);
    if(size<=0||size>184||size%8||!begin_scratch(amx,253,&offset,&buffer))return -1;
    encode_boot_slot(buffer, encrypted, size, alphabet);
    native(SONIC_SET_SLOT,amx,(int[]){8,3,offset});
    end_scratch(amx,offset);
    return native(SONIC_COMMIT,amx,(int[]){4,4});
}
