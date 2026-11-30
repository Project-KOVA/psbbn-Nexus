/* SPDX-License-Identifier: MIT */
#include "nexus_game_bootstrap.h"
#include "nexus_library.h"
#include "nexus_sonic_settings.h"
#include <string.h>

static size_t length(const char *s, size_t limit)
{
    size_t n;
    if (!s) return limit;
    for (n = 0; n < limit && s[n]; ++n) {}
    return n;
}
static int game_id(const char *s)
{
    unsigned i;
    for (i = 0; i < 11; ++i) {
        char c = s[i];
        if (!c) return 0;
        if (i < 4 ? (c < 'A' || c > 'Z') : i == 4 ? c != '_' :
            i == 8 ? c != '.' : (c < '0' || c > '9')) return 0;
    }
    return 1;
}
static int executable(const char *s, char *partition)
{
    static const char prefix[] = "hdd0:PP.NEXUS.";
    static const char tail[] = ":pfs:/neutrino/neutrino.elf";
    size_t n = length(s, 254), end = 5;
    if (n == 254 || n < sizeof(prefix) || strncmp(s, prefix, sizeof(prefix)-1)) return 0;
    while (end < n && s[end] != ':') {
        char c = s[end];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) return 0;
        ++end;
    }
    if (end <= sizeof(prefix)-1 || end-5 >= NX_GAME_PARTITION_BYTES || strcmp(s+end, tail)) return 0;
    memcpy(partition, s+5, end-5);
    partition[end-5] = 0;
    return 1;
}
static int iso(const char *s)
{
    size_t n = length(s, NX_GAME_ISO_BYTES), component = 6, i;
    if (n == NX_GAME_ISO_BYTES || n < 11 ||
        (strncmp(s, "ata0:/", 6) && strncmp(s, "usb0:/", 6))) return 0;
    for (i = 6; i <= n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c && (c < 32 || c == 127 || c == ':' || c == '\\')) return 0;
        if (!c || c == '/') {
            size_t size = i-component;
            if (!size || (size == 1 && s[component] == '.') ||
                (size == 2 && s[component] == '.' && s[component+1] == '.')) return 0;
            component = i+1;
        }
    }
    return s[n-4] == '.' && (s[n-3] == 'i' || s[n-3] == 'I') &&
        (s[n-2] == 's' || s[n-2] == 'S') && (s[n-1] == 'o' || s[n-1] == 'O');
}
int nx_game_args(int argc, char *const argv[], struct nx_game_target *out,
                 char *stock[5], const char **settings)
{
    struct nx_game_target target = {0};
    unsigned display, compatibility;
    const char *descriptor, *p;
    int extra = argc == 7, base = 1+extra, i;
    uint64_t bytes = 0;
    if (!out || !stock || !settings) return 0;
    memset(out, 0, sizeof(*out));
    memset(stock, 0, 5*sizeof(*stock));
    *settings = NULL;
    if (!argv || (!extra && argc != 6)) return 0;
    for (i = 0; i < argc; ++i) if (length(argv[i], 254) == 254) return 0;
    if (extra && !(nx_sonic_decode('1', argv[1], &display, &compatibility) ||
                   nx_sonic_decode('2', argv[1], &display, &compatibility) ||
                   nx_sonic_decode('3', argv[1], &display, &compatibility) ||
                   nx_sonic_decode('4', argv[1], &display, &compatibility))) return 0;
    descriptor = argv[base];
    if (!executable(argv[0], target.partition) || strncmp(descriptor, "NXG1:", 5) ||
        !game_id(descriptor+5) || descriptor[16] != ':') return 0;
    memcpy(target.game_id, descriptor+5, 11);
    p = descriptor+17;
    if (*p < '1' || *p > '9') return 0;
    while (*p >= '0' && *p <= '9') {
        unsigned digit = (unsigned)(*p++ - '0');
        if (bytes > ((uint64_t)INT64_MAX-digit)/10) return 0;
        bytes = bytes*10+digit;
    }
    if (!bytes || bytes%2048 || p[0] != ':' || (p[1] != 'C' && p[1] != 'D') || p[2]) return 0;
    target.bytes = bytes;
    target.media = p[1] == 'C' ? NX_GAME_MEDIA_CD : NX_GAME_MEDIA_DVD;
    if (strcmp(argv[base+1], "-cwd=pfs0:/neutrino") || strcmp(argv[base+2], "-bsd=ata") ||
        strcmp(argv[base+3], "-bsdfs=exfat") || strncmp(argv[base+4], "-dvd=", 5) ||
        strncmp(argv[base+4]+5,"ata0:/",6) || !iso(argv[base+4]+5)) return 0;
    strcpy(target.iso, argv[base+4]+5);
    *out = target;
    stock[0] = argv[0];
    for (i = 1; i < 5; ++i) stock[i] = argv[base+i];
    *settings = extra ? argv[1] : NULL;
    return 1;
}
int nx_game_iso_size(const struct nx_game_target *target, const char *path, int64_t actual)
{
    return target && target->bytes && actual > 0 && (uint64_t)actual == target->bytes &&
        path && length(path, NX_GAME_ISO_BYTES) < NX_GAME_ISO_BYTES && !strcmp(path, target->iso);
}
int nx_game_id(const struct nx_game_target *target, const char *actual)
{
    return target && target->bytes && actual && length(actual, NX_GAME_ID_BYTES) == 11 &&
        !strcmp(actual, target->game_id);
}

static int field_hex(const char **input,uint64_t *value)
{
    const char *p=*input; unsigned n=0; uint64_t result=0;
    while(*p&&*p!='|') {
        int digit=nx_sonic_hex((unsigned char)*p++);
        if(digit<0||++n>16)return 0;
        result=(result<<4)|(unsigned)digit;
    }
    if(!n||*p!='|')return 0;
    *input=p+1;*value=result;return 1;
}
int nx_game_handoff(const char *token,struct nx_game_target *out,char settings[7])
{
    struct nx_game_target target={0};const char *p;uint64_t serial;
    unsigned display,compatibility;size_t n;
    if(!out||!settings)return 0;
    memset(out,0,sizeof(*out));settings[0]=0;
    n=length(token,177);
    if(n>=177||n<40||strncmp(token,"NXL2|",5))return 0;
    p=token+5;
    if(p[6]!='|')return 0;
    memcpy(settings,p,6);settings[6]=0;
    if(!nx_sonic_decode(settings[2],settings,&display,&compatibility))return 0;
    p+=7;
    if(!game_id(p)||p[11]!='|')return 0;
    memcpy(target.game_id,p,11);p+=12;
    if(!field_hex(&p,&target.bytes)||!field_hex(&p,&serial)||serial>UINT32_MAX||
       !field_hex(&p,&target.volume_offset)||!field_hex(&p,&target.volume_bytes)||
       !field_hex(&p,&target.modified_token)||!target.bytes||target.bytes>INT64_MAX||
       target.bytes%2048||!target.volume_offset||!target.volume_bytes||
       target.volume_offset>UINT64_MAX-target.volume_bytes)return 0;
    if(!strncmp(p,NX_LIBRARY_USB_TOKEN_PATH,sizeof(NX_LIBRARY_USB_TOKEN_PATH)-1)) {
        target.usb=1;
        p+=sizeof(NX_LIBRARY_USB_TOKEN_PATH)-1;
        if(settings[2]!='1')return 0;
    }
    if(strlen(p)+6>=sizeof(target.iso))return 0;
    target.volume_serial=(uint32_t)serial;
    strcpy(target.iso,target.usb?"usb0:/":"ata0:/");strcat(target.iso,p);
    if(!iso(target.iso)||strchr(p,'|'))return 0;
    target.media=!strncmp(p,"CD/",3)?NX_GAME_MEDIA_CD:!strncmp(p,"DVD/",4)?NX_GAME_MEDIA_DVD:0;
    if(!target.media)return 0;
    strcpy(target.partition,"PP.NEXUS.RUNTIME");*out=target;return 1;
}
