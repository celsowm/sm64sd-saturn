#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include "background.h"

typedef struct {
    uint16_t face,queue;
    sat_quad2_t projected;
} render_diag_blocker_t;

typedef struct {
    uint32_t count;
    render_diag_blocker_t blockers[8];
    uint32_t mapped,expected;
    uint32_t calls,potential,map_failed,changes,blocked;
    uint32_t profile_calls,profile_ticks_sum,profile_ticks_max,profile_ticks_last;
} render_support_diag_stats_t;

typedef struct {
    sat_scene_t *scene;
    sat_camera3d_t *view;
    sm64ds_background_t *castle;
    const sat_vec3_t *castle_vertices;
    const uint16_t *castle_indices;
    const sat_projected_vertex_t *castle_projected;
    const sat_projected_vertex_t *body_projected;
    const uint16_t *body_indices;
    const sat_vec3_t *body_vertices;
    const sat_projected_vertex_t *head_projected;
    const uint16_t *head_indices;
    const sat_vec3_t *head_vertices;
    const uint16_t *face_source;
    const uint16_t *flat_faces;
    const uint16_t *support_faces;
    const sat_vec3_t *support_normals;
    uint16_t flat_face_count;
    uint16_t support_face_count;
} render_diag_context_t;

typedef struct {
    sat_scene3d_instance_t *actor;
    sat_scene3d_instance_t *castle;
    sat_scene3d_instance_t *head;
    sat_scene3d_material_t *body_materials;
    sat_scene3d_material_t *castle_materials;
    sat_scene3d_material_t *head_materials;
    uint16_t *body_face_materials;
    uint16_t *castle_face_materials;
    sat_scene3d_instance_t *castle_segments;
    uint16_t body_material_count;
    uint16_t castle_material_count;
    uint16_t head_material_count;
    uint8_t castle_segment_count;
} render_diag_scene_context_t;

extern volatile render_support_diag_stats_t g_sm64ds_support_diag;

void render_diag_bind(const render_diag_context_t *context);
void render_diag_prepare_scene(const render_diag_scene_context_t *context);
void render_diag_far(uint16_t first,uint16_t end);
void render_diag_support(uint16_t first,uint16_t end,uint16_t actor_first,uint16_t actor_end);
void render_diag_pair(uint16_t ground_first,uint16_t ground_end,
                      uint16_t actor_first,uint16_t actor_end,uint16_t actor_head_end);
void render_diag_geometric(uint16_t first,uint16_t end);
