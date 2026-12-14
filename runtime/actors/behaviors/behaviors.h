#pragma once

#include "actors/actor.h"

void sm64ds_actor_behavior_update_chaser(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                                          const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_actor_behavior_update_boss(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                                       const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_actor_behavior_update_star(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                                       const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_actor_behavior_update_coin(sm64ds_actor_kind_t *, const sm64ds_player_t *,
                                       sm64ds_actor_hit_t *);
void sm64ds_actor_behavior_update_wanwan(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                                         const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_actor_behavior_update_ironball(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                                           const sm64ds_player_t *, sm64ds_actor_hit_t *);
uint8_t sm64ds_actor_boss_death_position(sat_vec3_t *position);
void sm64ds_actor_boss_record_death(const sat_vec3_t *position);
