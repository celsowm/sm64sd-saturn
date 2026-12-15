#pragma once

#include "actors/actor.h"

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
void sm64ds_kuribo_init(sm64ds_actor_kind_t *);
void sm64ds_kuribo_update(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                          const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_red_bombhei_init(sm64ds_actor_kind_t *);
void sm64ds_red_bombhei_update(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                               const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_boss_init(sm64ds_actor_kind_t *);
void sm64ds_pile_init(sm64ds_actor_kind_t *);
void sm64ds_cannon_shutter_init(sm64ds_actor_kind_t *);
void sm64ds_cannon_init(sm64ds_actor_kind_t *);
void sm64ds_cannon_update(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                          const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_waterbomb_init(sm64ds_actor_kind_t *);
void sm64ds_waterbomb_update(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                             const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_cannon_shutter_update(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                                  const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_pile_update(sm64ds_actor_kind_t *, const sm64ds_collision_t *,
                        const sm64ds_player_t *, sm64ds_actor_hit_t *);
void sm64ds_wanwan_init(sm64ds_actor_kind_t *);
void sm64ds_ironball_init(sm64ds_actor_kind_t *);
