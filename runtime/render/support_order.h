#pragma once

#include <stdint.h>
#include <saturn/scene.h>

typedef struct {
    sat_scene_t *scene;
    const sat_vec3_t *feet;
    const sat_vec3_t *camera_eye;
    const sat_projected_vertex_t *body_projected;
    const sat_projected_vertex_t *head_projected;
    uint16_t body_vertex_count;
    uint16_t head_vertex_count;

    const sat_vec3_t *world_vertices;
    const sat_projected_vertex_t *world_projected;
    const uint16_t *face_indices;
    uint16_t face_count;
    const uint16_t *plane_faces;
    const sat_vec3_t *plane_normals;
    const uint8_t *plane_segments;
    uint16_t plane_count;

    uint8_t segment_count;
    const uint16_t *segment_queue_first;
    const uint16_t *segment_queue_end;
    const uint16_t *segment_vertex_first;
    const sat_aabb3_t *segment_bounds;
    uint8_t skip_empty_segments;
    uint8_t use_visibility_mask;

    uint16_t castle_first;
    uint16_t castle_end;
    uint16_t shadow_first;
    uint16_t actor_first;
    uint16_t actor_end;
    uint8_t actor_group;

    const uint16_t *floor_decals;
    uint16_t floor_decal_count;
    uint32_t visible_segment_mask;
    uint16_t *support_pushed;
} render_support_order_context_t;

typedef struct {
    uint16_t *segment_plane_end;
    uint8_t segment_plane_end_ready;
} render_support_order_state_t;

void render_support_order_apply(const render_support_order_context_t *context,
                                render_support_order_state_t *state);
