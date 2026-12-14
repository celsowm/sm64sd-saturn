#include "actors/player_render.h"

#include "render/background.h"

sat_result_t sm64ds_player_render_init(
    const sat_model_asset_t *model,
    const sm64ds_player_render_buffers_t *buffers,
    sat_mesh_t *mesh) {
    if (!model || !buffers || !mesh || !buffers->vertices || !buffers->indices ||
        !buffers->textures || !buffers->materials || !buffers->face_materials)
        return SAT_ERR_INVALID_ARG;
    sat_result_t result = sat_mesh_init(mesh, buffers->vertices,
                                        buffers->vertex_capacity, buffers->indices,
                                        buffers->face_capacity);
    if (result != SAT_OK) return result;
    result = sat_model_copy_to_mesh(model, mesh);
    if (result != SAT_OK) return result;
    result = sat_model_upload_textures(model, buffers->textures,
                                       buffers->texture_capacity);
    if (result != SAT_OK) return result;

    for (uint16_t i = 0; i < model->texture_count; ++i) {
        buffers->materials[i] = (sat_scene3d_material_t){0};
        buffers->materials[i].rgb555 = sm64ds_texture_fallback(model, i);
        buffers->materials[i].kind = SAT_SCENE3D_INDEXED_TEXTURED;
        buffers->materials[i].texture = &buffers->textures[i];
        buffers->materials[i].color_calc_slot = SAT_INDEXED_SOLID_OPAQUE;
    }
    for (uint16_t i = 0; i < model->face_count; ++i)
        buffers->face_materials[i] = model->face_texture_indices[i];
    return SAT_OK;
}
