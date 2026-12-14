#pragma once

#include <stdint.h>
#include <saturn/scene.h>

typedef struct {
    sat_scene_t *scene;
    sat_camera3d_t *view;
    sat_scene3d_instance_t *instances;
    const sat_aabb3_t *bounds;
    const uint16_t *vertex_first;
    const uint16_t *face_count;
    sat_projected_vertex_t *projected_vertices;
    sat_scene3d_face_t *face_queue;
    uint16_t *queue_first;
    uint16_t *queue_end;
    uint16_t chunk_count;
    uint16_t projected_capacity;
    uint16_t projected_vertex_count;
    int32_t far_cull;
} render_slave_chunks_t;

struct sm64ds_slave_stats {
    uint32_t magic;
    uint32_t backend;
    uint32_t frames;
    uint32_t fallbacks;
    uint32_t skipped;
    uint32_t items;
    uint32_t reserved;
    uint32_t prepared;
    uint32_t wait_ticks;
    uint32_t declined;
    uint32_t plans;
};

extern struct sm64ds_slave_stats g_sm64ds_slave_stats;

void render_slave_chunks_setup(render_slave_chunks_t *chunks);
void render_slave_chunks_init(render_slave_chunks_t *chunks);
void render_slave_chunks_stop(render_slave_chunks_t *chunks);
uint8_t render_slave_chunks_begin(render_slave_chunks_t *chunks,uint16_t terrain_cap,
                                 int32_t far_cull);
uint16_t render_slave_chunks_submit_master(render_slave_chunks_t *chunks,uint16_t terrain_cap);
void render_slave_chunks_finish(render_slave_chunks_t *chunks);
