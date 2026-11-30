/* psbbn-Nexus
 * Copyright (C) 2026 Danny Nunez (dnunezx)
 */
/* Repair custom wallpaper composition; Original retains stock world planes. */
#include "paired_wallpapers.c"
static struct { int handle; unsigned role; } layers[16];
static int layer_owner,layer_textures[2];
static unsigned layer_sequence;

static int custom_background(void *amx) {
    const unsigned char *b=(void *)(uintptr_t)word(amx);
    return word(b+12)==1180 && word(b+16)==15988 && read_preference()>1;
}
static int call_native(unsigned entry,void *amx,const int *p) {
    return wp_call(entry,amx,(uintptr_t)p,0,0);
}
static int bits(float f) { union { float f; int i; } v={f};return v.i; }
static int layer_index(void *amx,int handle) {
    if(!custom_background(amx))return -1;
    for(unsigned i=0;i<16;i++)if(layers[i].handle==handle)return (int)i;
    return -1;
}
int paired_create_plane(void *amx,const int *args) {
    if(args[0]!=4 || !custom_background(amx) ||
       args[1]!=call_native(PAIR_SCENE,amx,(int[]){4,0}))
        return call_native(PAIR_PRIOR_PLANE,amx,args);
    int owner=call_native(PAIR_SELF,amx,(int[]){0});
    if(owner!=layer_owner) {
        layer_owner=owner;layer_sequence=0;layer_textures[0]=layer_textures[1]=0;
        for(unsigned i=0;i<16;i++)layers[i].handle=0;
    }
    int free_slot=-1;
    for(unsigned i=0;i<16;i++)if(!layers[i].handle ||
        !call_native(PAIR_VALID,amx,(int[]){4,layers[i].handle})) {free_slot=(int)i;break;}
    if(free_slot<0)return call_native(PAIR_PRIOR_PLANE,amx,args);
    int parent=call_native(PAIR_DISP2D,amx,(int[]){4,0});
    if(parent<=0)return call_native(PAIR_PRIOR_PLANE,amx,args);
    int handle=call_native(PAIR_PRIOR_PLANE,amx,(int[]){4,parent});
    if(handle>0) {layers[free_slot].handle=handle;layers[free_slot].role=layer_sequence++%2;}
    return handle;
}
int paired_set_texture(void *amx,const int *args) {
    int index=args[0]==16?layer_index(amx,args[1]):-1;
    if(index<0)return call_native(PAIR_PRIOR_TEXTURE,amx,args);
    unsigned role=layers[index].role;
    if(!layer_textures[role])layer_textures[role]=args[2];
    /* POOR reuses texture 1 for both planes; custom themes retain back/front. */
    int patched[]={16,args[1],layer_textures[role],args[3],args[4]};
    int result=call_native(PAIR_SET_TEXTURE,amx,patched);
    call_native(PAIR_SET_POS,amx,(int[]){20,args[1],bits(320),bits(240),0,0});
    call_native(PAIR_SET_SCALE,amx,(int[]){16,args[1],bits(640),bits(320),bits(1)});
    call_native(PAIR_SET_ROT,amx,(int[]){24,args[1],0,0,0,0,0});
    call_native(PAIR_SET_OPTION,amx,(int[]){12,args[1],0x5452535a,4});
    ++paired_wallpaper_debug[3];
    return result;
}
int paired_set_rotation(void *amx,const int *args) {
    if(args[0]==24 && layer_index(amx,args[1])>=0)
        return call_native(PAIR_SET_ROT,amx,(int[]){24,args[1],0,0,0,0,0});
    return call_native(PAIR_SET_ROT,amx,args);
}
