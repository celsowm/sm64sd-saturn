#include "props.h"
#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/math3d.h>
#include <saturn/model3d.h>

#define ONE SAT_FX16_ONE

sat_result_t stage_props_init(stage_props_asset_t *asset) {
    if (!asset || !asset->model) return SAT_ERR_INVALID_ARG;
    const sat_result_t result=sat_model_upload_textures(asset->model,&asset->texture,1u);
    if (result!=SAT_OK) return result;
    asset->material=(sat_scene3d_material_t){
        .kind=SAT_SCENE3D_INDEXED_TEXTURED,.rgb555=0,
        .texture=&asset->texture,.color_calc_slot=SAT_INDEXED_SOLID_OPAQUE
    };
    return SAT_OK;
}

uint32_t stage_props_vram_bytes(const stage_props_asset_t *asset) {
    return asset && asset->model?sat_model_vram_estimate_bytes(asset->model):0u;
}

static int area_visible(const uint8_t *areas,uint32_t index,uint32_t visible) {
    if (!areas || areas[index]==255u || areas[index]>=32u) return 1;
    return (visible&(1u<<areas[index]))!=0u;
}

static void submit_chains(const stage_props_t *props,const sat_vec3_t *forward,
                          const sat_vec3_t *right) {
    if (!props->actors) return;
    const stage_props_asset_t *asset=props->asset;
    const int32_t left_x=sat_fx16_mul(right->x,asset->tree_left);
    const int32_t left_z=sat_fx16_mul(right->z,asset->tree_left);
    const int32_t right_x=sat_fx16_mul(right->x,asset->tree_right);
    const int32_t right_z=sat_fx16_mul(right->z,asset->tree_right);
    for (uint32_t k=0;k<props->actor_count;++k) {
        sm64ds_actor_kind_t *chain=props->actors[k];
        if (chain->behavior!=SM64DS_ACTOR_WANWAN) continue;
        for (uint32_t i=0;i<chain->count;++i) {
            if (!area_visible(chain->area,i,props->visible_areas)) continue;
            if (chain->st[i]==SM64DS_ACTOR_DEAD) continue;
            sat_vec3_t a=chain->positions[i],b=chain->pos[i];
            a.y+=24*ONE;
            const int32_t dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
            const int32_t length_sq=(int32_t)(((int64_t)dx*dx+(int64_t)dy*dy+
                                                (int64_t)dz*dz)/ONE);
            if (length_sq<4*ONE) continue;
            const int32_t length=(int32_t)sat_isqrt32((uint32_t)length_sq);
            if (length<6*ONE) continue;
            const int32_t links=length/(6*ONE);
            for (int32_t s=1;s<links;++s) {
                const int32_t t=s*ONE/links;
                sat_vec3_t p={a.x+sat_fx16_mul(dx,t),a.y+sat_fx16_mul(dy,t),
                              a.z+sat_fx16_mul(dz,t)};
                const int32_t ddx=p.x-props->view->eye.x;
                const int32_t ddz=p.z-props->view->eye.z;
                const int32_t depth=sat_fx16_mul(ddx,forward->x)+sat_fx16_mul(ddz,forward->z);
                if (depth<2*ONE || depth>360*ONE) continue;
                const int32_t lateral=sat_fx16_mul(ddx,right->x)+sat_fx16_mul(ddz,right->z);
                if (sat_fx16_abs(lateral)>depth+8*ONE) continue;
                sat_quad3_t quad={.v={
                    {p.x-left_x,p.y-3*ONE,p.z-left_z},
                    {p.x+right_x,p.y-3*ONE,p.z+right_z},
                    {p.x+right_x,p.y+3*ONE,p.z+right_z},
                    {p.x-left_x,p.y+3*ONE,p.z-left_z}}};
                SAT_PANIC_IF_ERROR(sat_scene_submit_quad(props->scene,&quad,
                    &asset->material,SM64DS_ACTOR_PASS));
            }
        }
    }
}

void stage_props_submit(const stage_props_t *props) {
    if (!props || !props->asset || !props->view || !props->scene || !props->trees_drawn) return;
    *props->trees_drawn=0;
    const stage_props_asset_t *asset=props->asset;
    sat_vec3_t forward={props->view->target.x-props->view->eye.x,0,
                        props->view->target.z-props->view->eye.z};
    sat_vec3_normalize(&forward,&forward);
    if (!forward.x && !forward.z) return;
    const sat_vec3_t right={-forward.z,0,forward.x};
    const int32_t left_x=sat_fx16_mul(right.x,asset->tree_left);
    const int32_t left_z=sat_fx16_mul(right.z,asset->tree_left);
    const int32_t right_x=sat_fx16_mul(right.x,asset->tree_right);
    const int32_t right_z=sat_fx16_mul(right.z,asset->tree_right);
    submit_chains(props,&forward,&right);
    for (uint32_t i=0;i<asset->tree_count;++i) {
        if (!area_visible(asset->tree_areas,i,props->visible_areas)) continue;
        const sat_vec3_t pos=asset->tree_positions[i];
        const int32_t dx=pos.x-props->view->eye.x,dz=pos.z-props->view->eye.z;
        const int32_t depth=sat_fx16_mul(dx,forward.x)+sat_fx16_mul(dz,forward.z);
        if (depth<8*ONE) continue;
        const int32_t lateral=sat_fx16_mul(dx,right.x)+sat_fx16_mul(dz,right.z);
        if (sat_fx16_abs(lateral)>depth+24*ONE) continue;
        sat_quad3_t quad={.v={
            {pos.x+left_x,pos.y+asset->tree_top,pos.z+left_z},
            {pos.x+right_x,pos.y+asset->tree_top,pos.z+right_z},
            {pos.x+right_x,pos.y+asset->tree_bottom,pos.z+right_z},
            {pos.x+left_x,pos.y+asset->tree_bottom,pos.z+left_z}}};
        SAT_PANIC_IF_ERROR(sat_scene_submit_quad(props->scene,&quad,
            &asset->material,SM64DS_ACTOR_PASS));
        ++*props->trees_drawn;
    }
}
