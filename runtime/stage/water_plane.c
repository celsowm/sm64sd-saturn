#include "water_plane.h"
#include "stage_data.h"
#include "../render/background.h"
#include <saturn/water_plane.h>
#include <saturn/vdp1.h>

static sat_water_plane_t plane __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_t material;

#if CASTLE_WATER_TEXTURE_AVAILABLE
static sat_vdp1_texture_t textures[CASTLE_WATER_TEX_PHASES];
static uint16_t lut_uploaded[16];
static void water_material_init(void) {
    SAT_PANIC_IF_ERROR(sat_vdp1_upload_lut(castle_water_lut,&lut_uploaded[0]));
    for (uint32_t phase=0;phase<CASTLE_WATER_TEX_PHASES;++phase) {
        sat_vdp1_texture_t tex;
        SAT_PANIC_IF_ERROR(sat_tex_upload_lut4_pixels(&tex,castle_water_pixels[phase],
            CASTLE_WATER_TEX_WIDTH,CASTLE_WATER_TEX_HEIGHT,lut_uploaded[0]));
        textures[phase]=tex;
    }
    material=(sat_scene3d_material_t){
        .kind=SAT_SCENE3D_INDEXED_TEXTURED,
        .rgb555=SAT_RGB555(5,16,26),
        .texture=&textures[0],
        .color_calc_slot=SAT_INDEXED_SOLID_OPAQUE,
        .sprite_flags=SAT_SPRITE_FLAG_MESH,
    };
}
static void water_material_pick(uint32_t ticks) {
    const uint32_t phase=((ticks*CASTLE_WATER_TEX_STEP_S)>>8)%CASTLE_WATER_TEX_PHASES;
    material.texture=&textures[phase];
}
#else
static void water_material_init(void) {
    material=(sat_scene3d_material_t){.kind=SAT_SCENE3D_RGB,
        .rgb555=SAT_RGB555(5,16,26),.color_calc_slot=SAT_INDEXED_SOLID_OPAQUE,
        .sprite_flags=SAT_SPRITE_FLAG_MESH};
}
static void water_material_pick(uint32_t ticks) { (void)ticks; }
#endif

void stage_water_init(void) { water_material_init(); }

uint16_t stage_water_draw(const stage_water_data_t *water,sat_scene_t *scene,
                          const sat_camera3d_t *camera,uint32_t ticks,uint16_t pass) {
    if (!water || !water->plane_available) return 0u;
    sat_vec3_t forward={0,0,0};
    const sat_vec3_t delta={camera->target.x-camera->eye.x,0,camera->target.z-camera->eye.z};
    sat_vec3_normalize(&forward,&delta);
    const int32_t eye_h=camera->eye.y-water->surface_y;
    const sat_water_plane_config_t config={
        .min_x=water->min_x,.max_x=water->max_x,
        .min_z=water->min_z,.max_z=water->max_z,
        .surface=water->surface_y,.cell=32*65536,.cells=WATER_PLANE_CELLS,.rings=WATER_PLANE_RINGS,
        .underside=(uint8_t)(camera->eye.y<water->surface_y),
        .wobble=0,.period=12*65536,.speed=6,.tick=ticks,
        .near_color=sat_gouraud_rgb(-11,0,10),.far_color=sat_gouraud_rgb(-8,4,12),
        .glint=3,.forward_x=forward.x,.forward_z=forward.z,
        .behind=(eye_h<0?-eye_h:eye_h)+4*65536};
    SAT_PANIC_IF_ERROR(sat_water_plane_build(&plane,&config,camera->eye.x,camera->eye.z));
    water_material_pick(ticks);
    const sat_scene3d_material_t rings[WATER_PLANE_RINGS]={material,material,material,material};
    const uint16_t before=scene->faces.count;
    SAT_PANIC_IF_ERROR(sat_water_plane_submit(scene,&plane,rings,pass));
    return (uint16_t)(scene->faces.count-before);
}
uint16_t stage_water_terrain_capacity(uint16_t capacity) {
    return (uint16_t)(capacity-WATER_PLANE_RINGS*WATER_PLANE_CELLS*WATER_PLANE_CELLS);
}
void stage_water_split_actor(const stage_water_data_t *water,
                             const sat_camera3d_t *camera,
                             sat_scene3d_instance_t *body,
                             sat_scene3d_instance_t *head) {
    if (!water || !water->plane_available) return;
    const uint8_t eye_above=camera->eye.y>=water->surface_y;
    const uint16_t near_pass=SM64DS_ACTOR_PASS,far_pass=SM64DS_FAR_WATER_PASS;
    body->split_y=head->split_y=water->surface_y;
    body->pass=head->pass=eye_above?near_pass:far_pass;
    body->split_pass=head->split_pass=eye_above?far_pass:near_pass;
}
