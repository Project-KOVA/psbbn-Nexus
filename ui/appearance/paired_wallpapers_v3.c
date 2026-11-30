/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Restore stock-message-driven image stages instead of permanent compositing. */
#define paired_create_plane paired_v2_create_plane
#define paired_set_texture paired_v2_set_texture
#include "paired_wallpapers_v2.c"
#undef paired_create_plane
#undef paired_set_texture
#ifndef PAIRED_STAGE_SET_TEXTURE
#define PAIRED_STAGE_SET_TEXTURE paired_set_texture
#endif

static unsigned wallpaper_stage;
volatile unsigned paired_stage_history[24];
static void record_stage(unsigned stage,unsigned tag) {
    wallpaper_stage=stage;
    unsigned count=paired_stage_history[0];
    if(count<7) {
        paired_stage_history[1+count*3]=stage;
        paired_stage_history[2+count*3]=tag;
        paired_stage_history[3+count*3]=layer_sequence;
        paired_stage_history[0]=count+1;
    }
    paired_wallpaper_debug[4]=stage;
}
int paired_create_plane(void *amx,const int *args) {
    int prior_owner=layer_owner;
    int result=paired_v2_create_plane(amx,args);
    if(prior_owner!=layer_owner)record_stage(0,0);
    return result;
}
int PAIRED_STAGE_SET_TEXTURE(void *amx,const int *args) {
    int result=paired_v2_set_texture(amx,args);
    int index=args[0]==16?layer_index(amx,args[1]):-1;
    if(index<0)return result;
    if(layers[index].role==1) {
        /* The stock controller still owns both handles/fade completion, but
         * only one custom image is shown. Avoid double additive brightness. */
        call_native(PAIR_HIDE,amx,(int[]){4,args[1]});
    } else {
        int tex=layer_textures[wallpaper_stage];
        if(tex)call_native(PAIR_SET_TEXTURE,amx,(int[]){16,args[1],tex,args[3],args[4]});
    }
    return result;
}
int paired_receive(void *amx,const int *args) {
    int result=call_native(PAIR_PRIOR_RECEIVE,amx,args);
    if(result && args[0]==20 && custom_background(amx)) {
        int *tag=0;
        int status=wp_call(PAIR_AMX_GET_ADDR,amx,args[1],(uintptr_t)&tag,0);
        if(!status && tag) {
            /* Tags are the signed controller's actual message IDs. The next
             * stock fade/recreation uses this stage; no added clock/timer. */
            if((unsigned)*tag==0x48434952U)record_stage(0,(unsigned)*tag); /* RICH */
            if((unsigned)*tag==0x524f4f50U)record_stage(1,(unsigned)*tag); /* POOR */
        }
    }
    return result;
}
