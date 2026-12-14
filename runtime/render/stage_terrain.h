#ifndef SM64DS_RENDER_STAGE_TERRAIN_H
#define SM64DS_RENDER_STAGE_TERRAIN_H

#include <stdint.h>
#include <saturn/scene.h>
#include "stage_geometry.h"
#include "../stage/descriptor.h"
#include "../stage/rooms.h"

typedef struct {
    const stage_desc_t *stage;
    sat_scene_t *scene;
    const sat_camera3d_t *view;
    sat_scene3d_instance_t *whole_stage;
    render_stage_geometry_group_t *rooms;
    render_stage_geometry_group_t *chunks;
    const stage_rooms_state_t *room_state;
    sat_projected_vertex_t *projected_vertices;
    uint16_t projected_capacity;
    uint16_t projected_vertex_count;
    uint16_t overlay_reserve;
    uint32_t ticks;
    uint8_t intro_active;
    uint8_t terrain_enabled;
    uint8_t *chunks_drawn;
} render_stage_terrain_context_t;

typedef struct {
    uint16_t face_first;
    uint16_t face_end;
    uint16_t clipped_faces;
    uint16_t water_plane_faces;
} render_stage_terrain_result_t;

render_stage_terrain_result_t render_stage_terrain_submit(
    const render_stage_terrain_context_t *context);

#endif
