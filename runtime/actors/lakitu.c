#include "lakitu.h"
#include "render/background.h"
#include "render/pose.h"
#include "lakitu_actor.h"
#include <saturn/app.h>
#include <saturn/skin3d.h>

#define ONE SAT_FX16_ONE
#define V LAKITU_ACTOR_VERTEX_COUNT
#define F LAKITU_ACTOR_FACE_COUNT
#define J LAKITU_ACTOR_JOINT_COUNT
#define T LAKITU_ACTOR_TEXTURE_COUNT

static sat_vec3_t vertices[V] __attribute__((section(".wram_l"),aligned(4)));
static sat_vec3_t world_vertices[V] __attribute__((section(".wram_l"),aligned(4)));
static sat_projected_vertex_t projected[V] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t indices[F*4u] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t face_materials[F] __attribute__((section(".wram_l"),aligned(4)));
static sat_vdp1_texture_t textures[T] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_t materials[T+1u] __attribute__((section(".wram_l"),aligned(4)));
static sat_mesh_t mesh;
static sat_skeleton_pose_joint_t pose[J];
static sat_vec3_t scales[J];
static sat_mat4_t bones[J];
static sat_mat4_t world;
static sat_aabb3_t bounds;
static sat_scene3d_instance_t instance;
static uint8_t visible;

void sm64ds_lakitu_init(void) {
    SAT_PANIC_IF_ERROR(sat_mesh_init(&mesh,vertices,V,indices,F));
    SAT_PANIC_IF_ERROR(sat_model_copy_to_mesh(&lakitu_actor_model,&mesh));
    SAT_PANIC_IF_ERROR(sat_model_upload_textures(&lakitu_actor_model,textures,T));
    for (uint16_t i=0u;i<T;++i) {
        materials[i]=(sat_scene3d_material_t){
            .kind=SAT_SCENE3D_INDEXED_TEXTURED,
            .rgb555=sm64ds_texture_fallback(&lakitu_actor_model,i),
            .texture=&textures[i],
            .color_calc_slot=SAT_INDEXED_SOLID_OPAQUE
        };
    }
    materials[T]=(sat_scene3d_material_t){
        .kind=SAT_SCENE3D_RGB,.rgb555=SAT_RGB555(28,28,28),
        .texture=0,.color_calc_slot=SAT_INDEXED_SOLID_OPAQUE
    };
    for (uint16_t i=0u;i<F;++i) {
        const uint16_t texture=lakitu_actor_model.face_texture_indices[i];
        face_materials[i]=(texture<T)?texture:T;
    }
    instance=(sat_scene3d_instance_t){
        .mesh=&mesh,.materials=materials,.material_count=(uint16_t)(T+1u),
        .face_materials=face_materials,.world=&world,.pass=SM64DS_ACTOR_PASS,
        .cull_backfaces=SAT_SCENE3D_CULL_SCREEN
    };
}

void sm64ds_lakitu_update(const stage_intro_frame_t *frame) {
    if (!frame) return;
    visible=frame->lakitu_visible;
    if (!visible) return;
    const sat_skeleton_clip_t *clip=&lakitu_actor_clips[0];
    SAT_PANIC_IF_ERROR(sat_clip_sample(clip,frame->lakitu_anim,pose,J));
    SAT_PANIC_IF_ERROR(sm64ds_clip_sample_scale(&lakitu_actor_scale_clips[0],clip,
        frame->lakitu_anim,scales,J));
    SAT_PANIC_IF_ERROR(sm64ds_pose_world_matrices(&lakitu_actor_skeleton,pose,scales,bones,J));
    SAT_PANIC_IF_ERROR(sat_skin_update_mesh(&lakitu_actor_skin,bones,J,&mesh,0,&bounds));
    sat_model_transform3d_t transform;
    sat_model_transform3d_identity(&transform);
    transform.position=frame->lakitu_position;
    transform.rotation_deg.y=frame->lakitu_yaw;
    transform.scale=(sat_vec3_t){ONE/2,ONE/2,ONE/2};
    SAT_PANIC_IF_ERROR(sat_model_transform3d_matrix(&transform,&world));
}

void sm64ds_lakitu_submit(sat_scene_t *scene) {
    if (visible)
        SAT_PANIC_IF_ERROR(sat_scene_submit_instance(scene,&instance,
            SAT_SCENE3D_SLOT_INHERIT,projected,world_vertices));
}

uint32_t sm64ds_lakitu_vram_bytes(void) {
    return sat_model_vram_estimate_bytes(&lakitu_actor_model);
}

uint16_t sm64ds_lakitu_frame_count(void) {
    return lakitu_actor_clips[0].frame_count;
}
