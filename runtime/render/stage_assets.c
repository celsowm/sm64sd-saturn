#include "stage_assets.h"

sat_result_t render_stage_assets_init(
    const render_stage_assets_context_t *context) {
    sat_result_t result = sm64ds_player_render_init(
        context->player_model, context->player_buffers, context->player_mesh);
    if (result != SAT_OK) return result;

    result = sm64ds_background_init(context->castle, context->castle_model,
                                    context->castle_buffers);
    if (result != SAT_OK) return result;
    result = sm64ds_background_enable_mesh_alpha(
        context->castle, context->castle_face_alpha,
        context->castle_materials, context->castle_face_materials,
        context->castle_material_capacity);
    if (result != SAT_OK) return result;

    result = sm64ds_background_init(context->head, context->head_model,
                                    context->head_buffers);
    if (result != SAT_OK) return result;

    context->head->instance.pass = SM64DS_ACTOR_PASS;
    context->head->instance.cull_backfaces = SAT_SCENE3D_CULL_SCREEN;
    context->castle->instance.pass = SM64DS_ACTOR_PASS;
    context->castle->instance.world = 0;
    context->castle->instance.cull_backfaces = SAT_SCENE3D_CULL_SCREEN;
    context->castle->instance.double_sided_faces =
        context->castle_double_sided_faces;
    *context->player_instance = (sat_scene3d_instance_t){
        .mesh = context->player_mesh,
        .materials = context->player_buffers->materials,
        .material_count = context->player_model->texture_count,
        .face_materials = context->player_buffers->face_materials,
        .world = context->player_world,
        .pass = SM64DS_ACTOR_PASS,
        .cull_backfaces = SAT_SCENE3D_CULL_SCREEN,
    };
    return SAT_OK;
}
