#pragma once

#include <stdint.h>
#include "../player/player.h"

void stage_pass_doors_apply(const sat_vec3_t *positions,
                            const int16_t *yaw_degrees,
                            uint8_t count,
                            sm64ds_player_t *player,
                            const sm64ds_collision_t *collision,
                            uint32_t wall_hits_before,
                            int *facing_degrees);
