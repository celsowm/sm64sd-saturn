#include "stage_geometry.h"

#include <saturn/app.h>
#include "stage_chunks.h"
#include "stage_data.h"

static sat_mesh_t room_meshes[STAGE_ROOM_CAP];
static sat_scene3d_instance_t room_instances[STAGE_ROOM_CAP];
static sat_scene3d_instance_binding_t room_bindings[STAGE_ROOM_CAP];
static uint16_t room_qfirst[STAGE_ROOM_CAP],room_qend[STAGE_ROOM_CAP];
static sat_mesh_t chunk_meshes[STAGE_CHUNK_CAP] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_instance_t chunk_instances[STAGE_CHUNK_CAP] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_instance_binding_t chunk_bindings[STAGE_CHUNK_CAP]
    __attribute__((section(".wram_l"),aligned(4)));
#if STAGE_CHUNK_CAP <= 96u
static uint16_t chunk_qfirst[STAGE_CHUNK_CAP]
    __attribute__((section(".wram_l"),aligned(4)));
static uint16_t chunk_qend[STAGE_CHUNK_CAP]
    __attribute__((section(".wram_l"),aligned(4)));
#else
static uint16_t chunk_qfirst[STAGE_CHUNK_CAP],chunk_qend[STAGE_CHUNK_CAP];
#endif
static sat_scene3d_material_programs_t castle_programs;
static sat_scene3d_material_program_t castle_prog_entries[CASTLE_TEXTURE_COUNT*2]
    __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_instance_binding_t castle_binding;

static void init_segment_mesh(sat_mesh_t *mesh,
                              sat_scene3d_instance_t *instance,
                              const render_stage_geometry_context_t *c,
                              uint16_t first_face,uint16_t face_count,
                              uint16_t first_vertex,uint16_t vertex_count,
                              const sat_aabb3_t *bounds) {
    for (uint32_t k=(uint32_t)first_face*4u;
         k<(uint32_t)(first_face+face_count)*4u;++k)
        c->castle_indices[k]=(uint16_t)(c->castle_indices[k]-first_vertex);
    SAT_PANIC_IF_ERROR(sat_mesh_init(mesh,&c->castle_vertices[first_vertex],
        vertex_count,&c->castle_indices[(uint32_t)first_face*4u],face_count));
    mesh->vertex_count=vertex_count;
    mesh->face_count=face_count;
    *instance=(sat_scene3d_instance_t){
        .mesh=mesh,.materials=c->materials,.material_count=c->material_count,
        .face_materials=&c->face_materials[first_face],.world=0,.bounds=bounds,
        .pass=SM64DS_ACTOR_PASS,.cull_backfaces=SAT_SCENE3D_CULL_SCREEN,
        .double_sided_faces=&c->double_sided_faces[first_face]
    };
}

void render_stage_geometry_meshes_init(
    const render_stage_geometry_context_t *c,
    render_stage_geometry_group_t *rooms,
    render_stage_geometry_group_t *chunks) {
    *rooms=(render_stage_geometry_group_t){
        .instances=room_instances,.queue_first=room_qfirst,.queue_end=room_qend,
        .count=c->stage->rooms?c->stage->rooms->count:0u
    };
    *chunks=(render_stage_geometry_group_t){
        .instances=chunk_instances,.queue_first=chunk_qfirst,.queue_end=chunk_qend,
        .count=(c->stage->chunks && c->stage->chunks->count>1u)?c->stage->chunks->count:0u
    };
    if (c->stage->rooms) {
        const stage_rooms_data_t *data=c->stage->rooms;
        for (uint8_t r=0;r<data->count;++r)
            init_segment_mesh(&room_meshes[r],&room_instances[r],c,
                data->face_first[r],data->face_count[r],
                data->vertex_first[r],data->vertex_count[r],&data->bounds[r]);
    }
    if (chunks->count) {
        const stage_chunks_data_t *data=c->stage->chunks;
        for (uint8_t i=0;i<data->count;++i)
            init_segment_mesh(&chunk_meshes[i],&chunk_instances[i],c,
                data->face_first[i],data->face_count[i],
                data->vertex_first[i],data->vertex_count[i],&data->bounds[i]);
    }
}

static void bind_group(const render_stage_geometry_context_t *c,
                       const render_stage_geometry_group_t *group,
                       sat_mesh_t *meshes,
                       sat_scene3d_instance_binding_t *bindings) {
    for (uint8_t i=0;i<group->count;++i) {
        const uint16_t offset=(uint16_t)(group->instances[i].face_materials-c->face_materials);
        SAT_PANIC_IF_ERROR(sat_scene3d_instance_binding_init(&bindings[i],&meshes[i],
            c->materials,c->material_count,&c->face_materials[offset]));
        bindings[i].programs=&castle_programs;
        group->instances[i].validated_binding=&bindings[i];
    }
}

void render_stage_geometry_bind(
    const render_stage_geometry_context_t *c,
    const render_stage_geometry_group_t *rooms,
    const render_stage_geometry_group_t *chunks) {
    SAT_PANIC_IF_ERROR(sat_scene3d_material_programs_init(&castle_programs,
        c->materials,c->material_count,castle_prog_entries,c->material_count));
    if (rooms->count) bind_group(c,rooms,room_meshes,room_bindings);
    else if (chunks->count) {
        bind_group(c,chunks,chunk_meshes,chunk_bindings);
        render_stage_chunks_setup(c->stage->chunks,c->scene,c->view,
            chunks->instances,c->projected_vertices,c->face_queue,
            chunks->queue_first,chunks->queue_end,
            c->projected_capacity,c->projected_vertex_count);
        render_stage_chunks_init();
    }
    else {
        SAT_PANIC_IF_ERROR(sat_scene3d_instance_binding_init(&castle_binding,
            c->castle_mesh,c->materials,c->material_count,c->face_materials));
        castle_binding.programs=&castle_programs;
        c->castle_instance->validated_binding=&castle_binding;
    }
}
