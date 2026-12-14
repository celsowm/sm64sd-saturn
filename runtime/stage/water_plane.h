#pragma once
#include <stdint.h>
#include <saturn/scene.h>
#include "water.h"

void stage_water_init(void);
uint16_t stage_water_draw(const stage_water_data_t *,sat_scene_t *,
                          const sat_camera3d_t *,uint32_t ticks,uint16_t pass);
uint16_t stage_water_terrain_capacity(uint16_t capacity);
void stage_water_split_actor(const stage_water_data_t *,const sat_camera3d_t *,
                             sat_scene3d_instance_t *body,
                             sat_scene3d_instance_t *head);
#define WATER_PLANE_CELLS 4
#define WATER_PLANE_RINGS 4
