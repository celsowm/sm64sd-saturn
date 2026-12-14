#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include "../stage/chunks.h"
#include "../stage/water.h"

typedef struct {
    const stage_chunks_data_t *data;
    const stage_water_data_t *water;
    sat_scene_t *scene;
    const sat_camera3d_t *view;
    sat_projected_vertex_t *projected_vertices;
    sat_scene3d_instance_t *instances;
    uint16_t *queue_first;
    uint16_t *queue_end;
    uint16_t projected_capacity;
    uint16_t projected_vertex_count;
    uint16_t terrain_capacity;
    uint16_t actor_pass;
    uint16_t water_pass;
    uint16_t far_water_pass;
    uint32_t ticks;
    int32_t far_cull;
    uint8_t *drawn_count;
    uint16_t *water_faces;
} render_stage_chunks_submit_t;

void render_stage_chunks_setup(const stage_chunks_data_t *data,
                               sat_scene_t *scene,
                               sat_camera3d_t *camera,
                               sat_scene3d_instance_t *instances,
                               sat_projected_vertex_t *projected_vertices,
                               sat_scene3d_face_t *face_queue,
                               uint16_t *queue_first,
                               uint16_t *queue_end,
                               uint16_t projected_capacity,
                               uint16_t projected_vertex_count);
void render_stage_chunks_init(void);
void render_stage_chunks_stop(void);
void render_stage_chunks_restart(void);
uint8_t render_stage_chunks_submit(const render_stage_chunks_submit_t *submit);
