/* SPDX-License-Identifier: MIT. PsxCore types retain their upstream license. */
#include "nexus_ps1_core.h"
#include <string.h>

/* Called after initial file preparation and again after the POPS reset.
 * Native requests expose marker/path/size/header, not Nexus's raw timestamp
 * or exFAT geometry. The dashboard must validate those before handoff. */
const char *nx_ps1_native_guard(const struct nx_ps1_request *expected,const NpFileLaunchRequest *actual)
{
    struct nx_ps1_arguments args;
    const char *error;
    if(!actual || !nx_ps1_arguments_build(expected,&args))return "nexus-ps1-request";
    error=np_file_launch_check(actual,sizeof(*actual),NULL);if(error)return error;
    if(actual->disc.backend!=NP_FILE_BACKEND_ATA || actual->disc.device ||
       actual->saves.backend!=NP_FILE_BACKEND_ATA || actual->saves.device)
        return "nexus-ps1-backend";
    if(actual->image_bytes!=expected->image_bytes ||
       strcmp(actual->disc_path,args.file+6) || strcmp(actual->runtime_root,"/POPS") ||
       memcmp(actual->header_sha1,expected->header_sha1,20) ||
       memcmp(actual->disc_volume,expected->volume_id,16) ||
       memcmp(actual->save_volume,expected->volume_id,16))return "nexus-ps1-identity";
    if((!(expected->card_mode & NX_PS1_CARD_PHYSICAL_READ) && strcmp(actual->cards[0],args.cards[0])) ||
       strcmp(actual->cards[1],args.cards[1]))
        return "nexus-ps1-cards";
    if(actual->options.mode!=NP_COMPAT_CUSTOM || actual->options.enable!=NP_FIX_LICENSE ||
       actual->options.disable!=NP_FIX_CODE_VALIDATION)return "nexus-ps1-options";
    return NULL;
}
