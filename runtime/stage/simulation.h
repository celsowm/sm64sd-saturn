#pragma once

#include <saturn/input.h>
#include "descriptor.h"
#include "../actors/actor.h"
#include "../camera/controller.h"
#include "../player/player.h"

typedef struct {
    sm64ds_player_t *player;
    const sm64ds_collision_t *collision;
    camera_controller_t *controller;
    const stage_desc_t *stage;
    int *facing;
    uint16_t *clip;
    int32_t *anim_time;
    uint8_t *stars;
    uint32_t *star_bits;
    uint8_t *boss_defeated;
    uint8_t swim_animations;
    sm64ds_actor_hit_t hit; /* actor results of the last step (audio observer) */
} stage_simulation_t;

/* Advance player movement, camera heading, stage doors, actors and animation
 * state by one fixed simulation step using the current controller input. */
void stage_simulation_step(stage_simulation_t *state,
                           const sat_pad_state_t *pad, uint8_t jump);
