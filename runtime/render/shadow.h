#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include <saturn/model3d.h>
#include "../player/player.h"

typedef struct {
    uint8_t floor_ok;
    int16_t floor_ny_pct;
    int16_t floor_height;
} render_shadow_stats_t;

typedef struct {
    sat_vdp1_texture_t texture;
    sat_scene3d_material_t material;
} render_shadow_t;

sat_result_t render_shadow_init(render_shadow_t *shadow);
uint32_t render_shadow_vram_bytes(void);
sat_result_t render_shadow_submit(render_shadow_t *shadow, sat_scene_t *scene,
                                  const sm64ds_collision_t *collision,
                                  const sm64ds_player_t *player,
                                  const sat_camera3d_t *camera,
                                  int32_t water_y, uint16_t actor_pass,
                                  uint16_t submerged_pass,
                                  render_shadow_stats_t *stats);
