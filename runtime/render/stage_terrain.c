#include "stage_terrain.h"

#include "stage_chunks.h"
#include "../stage/water_plane.h"
#include <saturn/core.h>
#include "stage_data.h"

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_DIAG_OBJECTS
#define SM64DS_DIAG_OBJECTS 15
#endif

render_stage_terrain_result_t render_stage_terrain_submit(
    const render_stage_terrain_context_t *c) {
    if (!c || !c->stage || !c->scene || !c->view || !c->whole_stage ||
        !c->rooms || !c->chunks || !c->projected_vertices || !c->chunks_drawn)
        return (render_stage_terrain_result_t){0};

    render_stage_terrain_result_t result={
        .face_first=c->scene->faces.count,
    };
    const uint16_t clipped_before=c->scene->faces.clipped_faces;
    if (c->terrain_enabled) {
        if (c->rooms->count) {
            for (uint8_t room=0;room<c->stage->rooms->count;++room) {
                c->rooms->queue_first[room]=c->scene->faces.count;
                if (!c->room_state || (c->room_state->visible_mask&(1u<<room))) {
                    const uint16_t vertex_first=c->stage->rooms->vertex_first[room];
                    SAT_PANIC_IF_ERROR(sat_scene_submit_instance(
                        c->scene,&c->rooms->instances[room],SAT_SCENE3D_SLOT_INHERIT,
                        &c->projected_vertices[vertex_first],0));
                }
                c->rooms->queue_end[room]=c->scene->faces.count;
            }
        } else if (c->stage->chunks && c->stage->chunks->count>1u) {
            *c->chunks_drawn=0u;
            const uint16_t intro_reserve=c->intro_active?540u:260u;
            const uint16_t face_capacity=(uint16_t)(2048u-c->overlay_reserve-intro_reserve);
            uint16_t chunk_water_faces=0u;
            const render_stage_chunks_submit_t submit={
                .data=c->stage->chunks,.water=c->stage->water,
                .scene=c->scene,.view=c->view,
                .projected_vertices=c->projected_vertices,
                .instances=c->chunks->instances,
                .queue_first=c->chunks->queue_first,.queue_end=c->chunks->queue_end,
                .projected_capacity=c->projected_capacity,
                .projected_vertex_count=c->projected_vertex_count,
                .terrain_capacity=stage_water_terrain_capacity(face_capacity),
                .actor_pass=SM64DS_ACTOR_PASS,.water_pass=SM64DS_WATER_PASS,
                .far_water_pass=SM64DS_FAR_WATER_PASS,.ticks=c->ticks,
                .far_cull=c->stage->far_cull,.drawn_count=c->chunks_drawn,
                .water_faces=&chunk_water_faces
            };
            const uint8_t water_drawn=render_stage_chunks_submit(&submit);
            result.water_plane_faces=water_drawn?chunk_water_faces:
                stage_water_draw(c->stage->water,c->scene,c->view,c->ticks,
                                 SM64DS_WATER_PASS);
        } else {
            SAT_PANIC_IF_ERROR(sat_scene_submit_instance(
                c->scene,c->whole_stage,SAT_SCENE3D_SLOT_INHERIT,
                c->projected_vertices,0));
        }
        if (!c->stage->chunks || c->stage->chunks->count<=1u)
            result.water_plane_faces=stage_water_draw(
                c->stage->water,c->scene,c->view,c->ticks,SM64DS_WATER_PASS);
    }
    result.face_end=c->scene->faces.count;
    result.clipped_faces=(uint16_t)(c->scene->faces.clipped_faces-clipped_before);
    return result;
}
