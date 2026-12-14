#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include "../stage/descriptor.h"

typedef struct {
    sat_scene3d_instance_t *instances;
    uint16_t *queue_first;
    uint16_t *queue_end;
    uint8_t count;
} render_stage_geometry_group_t;

typedef struct {
    const stage_desc_t *stage;
    sat_mesh_t *castle_mesh;
    sat_scene3d_instance_t *castle_instance;
    sat_scene_t *scene;
    sat_camera3d_t *view;
    sat_vec3_t *castle_vertices;
    uint16_t *castle_indices;
    uint16_t *face_materials;
    const uint8_t *double_sided_faces;
    sat_scene3d_material_t *materials;
    uint16_t material_count;
    sat_projected_vertex_t *projected_vertices;
    sat_scene3d_face_t *face_queue;
    uint16_t projected_capacity;
    uint16_t projected_vertex_count;
} render_stage_geometry_context_t;

void render_stage_geometry_meshes_init(
    const render_stage_geometry_context_t *context,
    render_stage_geometry_group_t *rooms,
    render_stage_geometry_group_t *chunks);
void render_stage_geometry_bind(
    const render_stage_geometry_context_t *context,
    const render_stage_geometry_group_t *rooms,
    const render_stage_geometry_group_t *chunks);
