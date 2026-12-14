#include "water_layers.h"

void render_water_layers_apply(const stage_chunks_data_t *chunks,
                               const stage_water_data_t *water,
                               const sat_camera3d_t *view,
                               sat_scene3d_instance_t *instances,
                               uint16_t actor_pass,
                               uint16_t water_pass,
                               uint16_t far_water_pass) {
    if (!chunks || !chunks->water_layers || !water) return;
    const uint8_t camera_above=view->eye.y>=water->surface_y;
    const uint16_t layer_pass[3]={
        camera_above?far_water_pass:actor_pass,
        water_pass,
        camera_above?actor_pass:far_water_pass
    };
    for (uint8_t c=0;c<chunks->count;++c)
        instances[c].pass=layer_pass[chunks->water_layers[c]];
}
