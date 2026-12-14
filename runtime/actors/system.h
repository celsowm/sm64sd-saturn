#pragma once

#include "actor.h"
#include <saturn/scene.h>

/* Upload and bind every actor kind linked by this stage. */
sat_result_t sm64ds_actor_system_init(sm64ds_actor_kind_t *const *kinds,
                                      uint32_t count);

/* Advance every stage actor and collect its interactions for one simulation
 * step. The stage applies the resulting coins, stars, bounce and damage. */
void sm64ds_actor_system_step(sm64ds_actor_kind_t *const *kinds, uint32_t count,
                              const sm64ds_collision_t *collision,
                              const sm64ds_player_t *player,
                              uint8_t grab, uint8_t throw,
                              sm64ds_actor_hit_t *hit);

/* Submit actor kinds for one view and report TATEFUDA placements for the HUD. */
void sm64ds_actor_system_draw(sm64ds_actor_kind_t *const *kinds, uint32_t count,
                              sat_scene_t *scene, const sat_vec3_t *eye,
                              const sat_vec3_t *target, const sat_vec3_t *player_feet,
                              uint32_t face_limit, uint32_t visible_areas,
                              uint16_t *signs_drawn, uint16_t *toads_drawn,
                              uint16_t *doors_drawn);
