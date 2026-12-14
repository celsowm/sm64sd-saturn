#include "stage_chunks.h"

#include <saturn/app.h>
#include "background.h"
#include "chunks.h"
#include "slave_chunks.h"
#include "water_layers.h"
#include "../stage/water_plane.h"

#include "stage_data.h"

#if STAGE_CHUNK_CAP <= 96u
static render_slave_chunks_t slave_chunks __attribute__((section(".wram_l"),aligned(4)));
#else
static render_slave_chunks_t slave_chunks;
#endif

#if !defined(SM64DS_VISUAL_DIAGNOSTICS)
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#if !SM64DS_VISUAL_DIAGNOSTICS && !defined(SM64DS_NO_SLAVE) && STAGE_CHUNK_CAP <= 96u
#define RENDER_STAGE_CHUNKS_SLAVE 1
#endif

void render_stage_chunks_setup(const stage_chunks_data_t *data,
                               sat_scene_t *scene,
                               sat_camera3d_t *camera,
                               sat_scene3d_instance_t *instances,
                               sat_projected_vertex_t *projected_vertices,
                               sat_scene3d_face_t *face_queue,
                               uint16_t *queue_first,
                               uint16_t *queue_end,
                               uint16_t projected_capacity,
                               uint16_t projected_vertex_count) {
    slave_chunks=(render_slave_chunks_t){
        .scene=scene,.view=camera,.instances=instances,
        .bounds=data->bounds,.vertex_first=data->vertex_first,
        .face_count=data->face_count,.projected_vertices=projected_vertices,
        .face_queue=face_queue,.queue_first=queue_first,.queue_end=queue_end,
        .chunk_count=data->count,.projected_capacity=projected_capacity,
        .projected_vertex_count=projected_vertex_count
    };
#ifdef RENDER_STAGE_CHUNKS_SLAVE
    render_slave_chunks_setup(&slave_chunks);
#endif
}

void render_stage_chunks_init(void) {
#ifdef RENDER_STAGE_CHUNKS_SLAVE
    render_slave_chunks_init(&slave_chunks);
#endif
}

void render_stage_chunks_stop(void) {
#ifdef RENDER_STAGE_CHUNKS_SLAVE
    render_slave_chunks_stop(&slave_chunks);
#endif
}

void render_stage_chunks_restart(void) {
#ifdef RENDER_STAGE_CHUNKS_SLAVE
    render_slave_chunks_init(&slave_chunks);
#endif
}

uint8_t render_stage_chunks_submit(const render_stage_chunks_submit_t *s) {
    render_water_layers_apply(s->data,s->water,s->view,s->instances,
        s->actor_pass,s->water_pass,s->far_water_pass);

#ifdef RENDER_STAGE_CHUNKS_SLAVE
        const int pending=render_slave_chunks_begin(&slave_chunks,
            s->terrain_capacity,s->far_cull);
        (void)render_slave_chunks_submit_master(&slave_chunks,s->terrain_capacity);
        /* Submit the water while the Slave prepares its far chunks. */
        const uint8_t water_available=s->water && s->water->plane_available;
        const uint16_t water_faces=water_available?
            stage_water_draw(s->water,s->scene,s->view,s->ticks,s->water_pass):0u;
        *s->water_faces=water_faces;
        if (pending) render_slave_chunks_finish(&slave_chunks);
        *s->drawn_count=0u;
        for (uint8_t c=0;c<s->data->count;++c)
            if (s->queue_end[c]>s->queue_first[c]) ++*s->drawn_count;
        return water_available;
#endif

    *s->drawn_count=0u;
    *s->water_faces=0u;
    for (uint8_t c=0;c<s->data->count;++c) {
        s->queue_first[c]=s->scene->faces.count;
        if (s->scene->faces.count<s->terrain_capacity &&
            !render_chunk_outside_radius(&s->data->bounds[c],&s->view->eye,s->far_cull)) {
            const uint16_t v0=s->data->vertex_first[c];
            SAT_PANIC_IF_ERROR(sat_scene_submit_instance(s->scene,&s->instances[c],
                SAT_SCENE3D_SLOT_INHERIT,&s->projected_vertices[v0],0));
        }
        s->queue_end[c]=s->scene->faces.count;
        if (s->queue_end[c]>s->queue_first[c]) ++*s->drawn_count;
    }
    return 0u;
}
