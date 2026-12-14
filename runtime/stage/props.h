#pragma once
#include <stdint.h>
#include <saturn/scene.h>
#include "../player/player.h"
#include "../actors/actor.h"
#include "../render/background.h"

typedef struct {
    const sat_model_asset_t *model;
    const sat_vec3_t *tree_positions;
    const uint8_t *tree_areas;
    int32_t tree_left, tree_right, tree_top, tree_bottom;
    uint16_t tree_count;
    sat_vdp1_texture_t texture;
    sat_scene3d_material_t material;
} stage_props_asset_t;

typedef struct {
    sat_scene_t *scene;
    const sat_camera3d_t *view;
    stage_props_asset_t *asset;
    sm64ds_actor_kind_t *const *actors;
    uint32_t actor_count;
    uint32_t visible_areas;
    uint16_t *trees_drawn;
} stage_props_t;

sat_result_t stage_props_init(stage_props_asset_t *asset);
uint32_t stage_props_vram_bytes(const stage_props_asset_t *asset);
void stage_props_submit(const stage_props_t *props);
