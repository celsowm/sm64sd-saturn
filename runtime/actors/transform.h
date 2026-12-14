#ifndef SM64DS_ACTOR_TRANSFORM_H
#define SM64DS_ACTOR_TRANSFORM_H

#include <saturn/scene.h>
#include "player/player.h"

void sm64ds_actor_transform(const sm64ds_player_t *player, int facing,
                            int32_t idle_ground_y, sat_mat4_t *world);

#endif
