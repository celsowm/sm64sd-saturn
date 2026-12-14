#ifndef SM64DS_PLAYER_RENDER_H
#define SM64DS_PLAYER_RENDER_H

#include <saturn/model3d.h>
#include <saturn/scene.h>

typedef struct {
    sat_vec3_t *vertices;
    uint16_t vertex_capacity;
    uint16_t *indices;
    uint16_t face_capacity;
    sat_vdp1_texture_t *textures;
    uint16_t texture_capacity;
    sat_scene3d_material_t *materials;
    uint16_t *face_materials;
} sm64ds_player_render_buffers_t;

/* Build the skinned player mesh and its indexed material table after sat_init. */
sat_result_t sm64ds_player_render_init(
    const sat_model_asset_t *model,
    const sm64ds_player_render_buffers_t *buffers,
    sat_mesh_t *mesh);

#endif
