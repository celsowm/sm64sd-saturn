#pragma once

#include "../paintings.h"

void stage_ripples_update(const stage_paintings_data_t *data,
                          stage_paintings_state_t *state,
                          const sat_vec3_t *player_feet);
void stage_ripples_draw(const stage_paintings_data_t *data,
                        stage_paintings_state_t *state,
                        sat_scene_t *scene,uint32_t ripple,
                        const sat_quad3_t *quad);
