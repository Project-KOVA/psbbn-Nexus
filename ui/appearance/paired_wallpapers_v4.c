/* Apply Eclipse's Cloud preset after the signed background's initial setup. */
#define paired_create_cloud paired_v3_create_cloud
#define PAIRED_STAGE_SET_TEXTURE paired_v3_set_texture
#include "paired_wallpapers_v3.c"
#undef paired_create_cloud
#undef PAIRED_STAGE_SET_TEXTURE

static void *pending_cloud_script;
static int pending_cloud_handle;

typedef struct { float red, green, blue, speed; int sprites; } EclipseCloudPreset;
#ifdef PAIRED_CLOUD_MENU
static EclipseCloudPreset eclipse_cloud_preset(void);
#else
static EclipseCloudPreset eclipse_cloud_preset(void) {
    return (EclipseCloudPreset){0.18f, 0.12f, 0.38f, 0.25f, 16};
}
#endif

int paired_create_cloud(void *amx, const int *args) {
    int handle = paired_v3_create_cloud(amx, args);
    if (args[0] == 4 && custom_background(amx) && selected == 3) {
        pending_cloud_script = handle > 0 ? amx : 0;
        pending_cloud_handle = handle;
    }
    return handle;
}

int paired_set_texture(void *amx, const int *args) {
    int result = paired_v3_set_texture(amx, args);
    if (amx != pending_cloud_script || selected != 3 || args[0] != 16 ||
        layer_index(amx, args[1]) < 0) return result;

    /* The first image-plane bind follows the stock Cloud color and counts.
     * The original wrapper keeps it hidden until the preset is ready. */
    int cloud = pending_cloud_handle;
    pending_cloud_script = 0;
    pending_cloud_handle = 0;
    if (!call_native(PAIR_VALID, amx, (int[]){4, cloud})) return result;

    EclipseCloudPreset preset = eclipse_cloud_preset();
    if (!preset.sprites) return result;
    const int main_sprites[] = {12, cloud, 0x5250534e, preset.sprites}; /* NSPR */
    const int secondary_sprites[] = {12, cloud, 0x5053444e, 0}; /* NDSP */
    const int speed[] = {12, cloud, 0x30445053, bits(preset.speed)}; /* SPD0 */
    const int color[] = {20, cloud, bits(preset.red), bits(preset.green), bits(preset.blue), bits(0.7f)};
    if (call_native(PAIR_SET_OPTION, amx, main_sprites) &&
        call_native(PAIR_SET_OPTION, amx, secondary_sprites) &&
        call_native(PAIR_SET_OPTION_F, amx, speed)) {
        call_native(PAIR_SET_COLOR, amx, color);
        call_native(PAIR_SHOW, amx, (int[]){4, cloud});
    }
    return result;
}
