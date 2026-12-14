#include "paintings.h"
#include "../render/background.h"
#include "paintings/ripples.h"
#include <saturn/app.h>
#include <saturn/math2d.h>
#include <saturn/math3d.h>

#define ONE SAT_FX16_ONE

sat_result_t stage_paintings_init(stage_paintings_asset_t *paintings) {
    if (!paintings || !paintings->model || !paintings->textures ||
        !paintings->materials || !paintings->texture_count)
        return SAT_ERR_INVALID_ARG;
    const sat_result_t result=sat_model_upload_textures(paintings->model,
        paintings->textures,paintings->texture_count);
    if (result!=SAT_OK) return result;
    for (uint16_t i=0;i<paintings->texture_count;++i) {
        paintings->materials[i]=(sat_scene3d_material_t){
            .kind=SAT_SCENE3D_INDEXED_TEXTURED,
            .rgb555=sm64ds_texture_fallback(paintings->model,i),
            .texture=&paintings->textures[i],
            .color_calc_slot=SAT_INDEXED_SOLID_OPAQUE
        };
    }
    paintings->data.painting_materials=paintings->materials;
    paintings->state.ripples=paintings->ripple_storage;
    paintings->state.ripples_ready=0u;
    return SAT_OK;
}

uint32_t stage_paintings_vram_bytes(const stage_paintings_asset_t *paintings) {
    return paintings && paintings->model?
        sat_model_vram_estimate_bytes(paintings->model):0u;
}

static int ripple_index(const stage_paintings_data_t *data,uint32_t painting) {
    for (uint8_t i=0;i<data->ripple_count;++i)
        if (data->ripple_paintings[i]==painting) return i;
    return -1;
}

static int area_is_visible(uint8_t use_mask,uint32_t mask,const uint8_t *areas,uint16_t i) {
    if (!use_mask || !areas) return 1;
    const uint8_t area=areas[i];
    return area<32u && (mask&(1u<<area));
}

void stage_paintings_draw(stage_paintings_asset_t *paintings,
                          sat_scene_t *scene,
                          const sat_vec3_t *player_feet,
                          const sat_vec3_t *camera_eye,
                          const sat_vec3_t *camera_target,
                          uint32_t visible_area_mask,
                          uint16_t *paintings_drawn) {
    if (paintings_drawn) *paintings_drawn=0;
    if (!paintings || !scene || !player_feet || !camera_eye || !camera_target) return;
    const stage_paintings_data_t *data=&paintings->data;
    stage_paintings_state_t *state=&paintings->state;
    sat_vec3_t forward={camera_target->x-camera_eye->x,0,camera_target->z-camera_eye->z};
    sat_vec3_normalize(&forward,&forward);
    if (!forward.x && !forward.z) return;
    stage_ripples_update(data,state,player_feet);

    for (uint16_t i=0;i<data->painting_count;++i) {
        if (!area_is_visible(data->use_area_mask,visible_area_mask,data->painting_rooms,i)) continue;
        const sat_quad3_t *q=&data->paintings[i];
        const int32_t cx=(q->v[0].x+q->v[2].x)>>1;
        const int32_t cz=(q->v[0].z+q->v[2].z)>>1;
        const int32_t dx=cx-camera_eye->x,dz=cz-camera_eye->z;
        const int32_t depth=sat_fx16_mul(dx,forward.x)+sat_fx16_mul(dz,forward.z);
        if (depth<-24*ONE) continue;
        const int ripple=data->ripple_count? ripple_index(data,i):-1;
        if (ripple>=0 && state->ripples && state->ripples[ripple].timer>0) {
            stage_ripples_draw(data,state,scene,(uint32_t)ripple,q);
            if (paintings_drawn) ++*paintings_drawn;
            continue;
        }
        const uint8_t texture=data->painting_texture_indices[i];
        SAT_PANIC_IF_ERROR(sat_scene_submit_quad(scene,q,
            &data->painting_materials[texture],SM64DS_ACTOR_PASS));
        if (paintings_drawn) ++*paintings_drawn;
    }

}
