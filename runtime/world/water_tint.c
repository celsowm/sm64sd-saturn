#include "water_tint.h"
#include <saturn/vdp2_color_offset.h>
#include <saturn/vdp2_layers.h>

#define WATER_TINT_FRAMES 8
static uint8_t fade;

void water_tint_update(const sm64ds_collision_t *collision, const sat_vec3_t *eye) {
    static const sat_vdp2_color_offset_t tint={-90,-40,-5};
    int32_t surface;
    const uint8_t under=sm64ds_water_surface(collision,eye->x,eye->z,eye->y,&surface)!=0;
    const uint8_t before=fade;
    if (under && fade<WATER_TINT_FRAMES) ++fade;
    else if (!under && fade>0) --fade;
    if (fade) {
        const sat_vdp2_color_offset_t off={(int16_t)(tint.r*fade/WATER_TINT_FRAMES),
            (int16_t)(tint.g*fade/WATER_TINT_FRAMES),
            (int16_t)(tint.b*fade/WATER_TINT_FRAMES)};
        (void)sat_vdp2_color_offset_set(SAT_VDP2_COLOR_OFFSET_B,&off);
        (void)sat_vdp2_color_offset_enable(SAT_VDP2_LAYER_SPRITE|SAT_VDP2_LAYER_BACK,
                                           SAT_VDP2_COLOR_OFFSET_B);
    } else if (before) {
        (void)sat_vdp2_color_offset_disable(SAT_VDP2_LAYER_SPRITE|SAT_VDP2_LAYER_BACK);
    }
    if (fade||before) (void)sat_vdp2_layers_commit();
}
