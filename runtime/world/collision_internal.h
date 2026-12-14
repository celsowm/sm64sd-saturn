#pragma once
#include "../player/player.h"

int sm64ds_floor_query(const sm64ds_collision_t *,int32_t,int32_t,int32_t,
                       int32_t *,sat_vec3_t *,uint8_t *,uint8_t *,uint8_t);
uint32_t sm64ds_collision_push_player(sm64ds_player_t *,const sm64ds_collision_t *,uint8_t);
void sm64ds_swim_leave(sm64ds_player_t *);
void sm64ds_swim_enter(sm64ds_player_t *,int32_t);
void sm64ds_swim_step(sm64ds_player_t *,const sm64ds_collision_t *,uint8_t);
const sm64ds_prism_t *sm64ds_collision_climb_contact(const sm64ds_collision_t *,const sat_vec3_t *,sat_vec3_t);
void sm64ds_climb_start(sm64ds_player_t *,const sm64ds_collision_t *,sat_vec3_t);
void sm64ds_climb_step(sm64ds_player_t *,const sm64ds_collision_t *,uint8_t);
