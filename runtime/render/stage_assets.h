#pragma once

#include <saturn/model3d.h>
#include <saturn/scene.h>
#include "actors/player_render.h"
#include "background.h"

/* Buffers remain owned and placed by the stage driver; this module owns the
 * setup rules for the player, stage background and head render assets. */
typedef struct {
    const sat_model_asset_t *player_model;
    const sm64ds_player_render_buffers_t *player_buffers;
    sat_mesh_t *player_mesh;
    const sat_model_asset_t *castle_model;
    sm64ds_background_t *castle;
    const sm64ds_background_buffers_t *castle_buffers;
    const uint8_t *castle_face_alpha;
    const uint8_t *castle_double_sided_faces;
    sat_scene3d_material_t *castle_materials;
    uint16_t *castle_face_materials;
    uint16_t castle_material_capacity;
    const sat_model_asset_t *head_model;
    sm64ds_background_t *head;
    const sm64ds_background_buffers_t *head_buffers;
    sat_scene3d_instance_t *player_instance;
    sat_mat4_t *player_world;
} render_stage_assets_context_t;

sat_result_t render_stage_assets_init(
    const render_stage_assets_context_t *context);
