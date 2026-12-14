#include "shadow.h"
#include <limits.h>

static const sat_vec3_t vertices[4]={
    {0,0,0},{SAT_FX16_ONE,0,0},{SAT_FX16_ONE,0,SAT_FX16_ONE},{0,0,SAT_FX16_ONE}
};
static const uint16_t indices[4]={0,1,2,3};
static const uint16_t face_textures[1]={0};
static uint8_t pixels[128];
static const uint16_t luts[16]={0x0000u,0x8000u};
static const sat_model_texture_asset_t texture_assets[1]={{
    .pixels=pixels,.width=16,.height=16,.palette_slot=0,
    .flags=SAT_MODEL_TEXTURE_LUT4,.pixel_count=256
}};
static const sat_model_asset_t model={
    .vertices=vertices,.vertex_count=4,.indices=indices,.face_count=1,
    .face_texture_indices=face_textures,.textures=texture_assets,.texture_count=1,
    .palettes_rgb555=0,.palette_count=0,.palette_base=0,.luts_rgb555=luts,.lut_count=1
};

sat_result_t render_shadow_init(render_shadow_t *shadow) {
    if (!shadow) return SAT_ERR_INVALID_ARG;
    for (int y=0;y<16;++y) {
        int dy=2*y-15;
        for (int x=0;x<16;x+=2) {
            int dx0=2*x-15,dx1=2*(x+1)-15;
            uint8_t hi=(dx0*dx0+dy*dy<=196)?1u:0u;
            uint8_t lo=(dx1*dx1+dy*dy<=196)?1u:0u;
            pixels[y*8+(x>>1)]=(uint8_t)((hi<<4)|lo);
        }
    }
    sat_result_t result=sat_model_upload_textures(&model,&shadow->texture,1);
    if (result!=SAT_OK) return result;
    shadow->material=(sat_scene3d_material_t){
        .kind=SAT_SCENE3D_INDEXED_TEXTURED,.rgb555=0,
        .texture=&shadow->texture,.color_calc_slot=SAT_INDEXED_SOLID_OPAQUE,
        .sprite_flags=SAT_SPRITE_FLAG_MESH
    };
    return SAT_OK;
}

uint32_t render_shadow_vram_bytes(void) {
    return sat_model_vram_estimate_bytes(&model);
}

sat_result_t render_shadow_submit(render_shadow_t *shadow, sat_scene_t *scene,
                                  const sm64ds_collision_t *collision,
                                  const sm64ds_player_t *player,
                                  const sat_camera3d_t *camera,
                                  int32_t water_y, uint16_t actor_pass,
                                  uint16_t submerged_pass,
                                  render_shadow_stats_t *stats) {
    if (!shadow || !scene || !collision || !player || !camera)
        return SAT_ERR_INVALID_ARG;
    int32_t floor_y=0;
    sat_vec3_t normal={0,SAT_FX16_ONE,0};
    if (!sm64ds_floor_normal(collision,player->feet.x,player->feet.z,
                             player->feet.y+4*SAT_FX16_ONE,&floor_y,&normal)) {
        if (stats) *stats=(render_shadow_stats_t){0,0,0};
        return SAT_OK;
    }
    int32_t height=player->feet.y-floor_y;
    if (height<0) height=0;
    if (stats) {
        stats->floor_ok=1;
        stats->floor_ny_pct=(int16_t)(((int64_t)normal.y*100+SAT_FX16_ONE/2)/SAT_FX16_ONE);
        stats->floor_height=(int16_t)(height/SAT_FX16_ONE);
    }
    if (height>48*SAT_FX16_ONE) return SAT_OK;
    int32_t radius=(SAT_FX16_ONE*13)/4-(height/20);
    if (radius<(SAT_FX16_ONE*7)/4) radius=(SAT_FX16_ONE*7)/4;
    sat_vec3_t u_raw={-normal.y,normal.x,0},u,v;
    (void)sat_vec3_normalize(&u,&u_raw);
    (void)sat_vec3_cross(&v,&normal,&u);
    (void)sat_vec3_scale(&u,&u,radius);
    (void)sat_vec3_scale(&v,&v,radius);
    sat_vec3_t center={player->feet.x+(normal.x*3)/8,
                       floor_y+(normal.y*3)/8,
                       player->feet.z+(normal.z*3)/8};
    sat_quad3_t quad={.v={
        {center.x-u.x-v.x,center.y-u.y-v.y,center.z-u.z-v.z},
        {center.x+u.x-v.x,center.y+u.y-v.y,center.z+u.z-v.z},
        {center.x+u.x+v.x,center.y+u.y+v.y,center.z+u.z+v.z},
        {center.x-u.x+v.x,center.y-u.y+v.y,center.z-u.z+v.z}
    }};
    uint16_t pass=actor_pass;
    if (water_y!=INT32_MIN && floor_y<water_y && camera->eye.y>=water_y)
        pass=submerged_pass;
    return sat_scene_submit_quad(scene,&quad,&shadow->material,pass);
}
