#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include "../stage/chunks.h"
#include "../stage/water.h"

void render_water_layers_apply(const stage_chunks_data_t *chunks,
                               const stage_water_data_t *water,
                               const sat_camera3d_t *view,
                               sat_scene3d_instance_t *instances,
                               uint16_t actor_pass,
                               uint16_t water_pass,
                               uint16_t far_water_pass);
