#pragma once

#include <stdint.h>
#include <saturn/model3d.h>
#include <saturn/scene.h>
#include <saturn/vdp1.h>

typedef struct {
    int32_t amplitude, phase_step, wavelength, radius;
    uint16_t duration;
} stage_ripple_wave_t;

typedef struct {
    int32_t timer;
    uint16_t phase;
    int32_t origin_u, origin_v;
    uint8_t armed;
} stage_ripple_state_t;

typedef struct {
    uint16_t painting_count;
    const sat_quad3_t *paintings;
    const uint8_t *painting_rooms;
    const uint8_t *painting_texture_indices;
    const sat_scene3d_material_t *painting_materials;
    uint8_t use_area_mask;
    uint8_t ripple_count, ripple_grid;
    uint16_t ripple_cells;
    const uint8_t *ripple_paintings;
    const uint16_t *ripple_tiles;
    const stage_ripple_wave_t *ripple_waves;
} stage_paintings_data_t;

typedef struct {
    stage_ripple_state_t *ripples;
    uint8_t ripples_ready;
} stage_paintings_state_t;

typedef struct {
    stage_paintings_data_t data;
    stage_paintings_state_t state;
    const sat_model_asset_t *model;
    sat_vdp1_texture_t *textures;
    sat_scene3d_material_t *materials;
    stage_ripple_state_t *ripple_storage;
    uint16_t texture_count;
} stage_paintings_asset_t;

sat_result_t stage_paintings_init(stage_paintings_asset_t *paintings);
uint32_t stage_paintings_vram_bytes(const stage_paintings_asset_t *paintings);

void stage_paintings_draw(stage_paintings_asset_t *paintings,
                          sat_scene_t *scene,
                          const sat_vec3_t *player_feet,
                          const sat_vec3_t *camera_eye,
                          const sat_vec3_t *camera_target,
                          uint32_t visible_area_mask,
                          uint16_t *paintings_drawn);
