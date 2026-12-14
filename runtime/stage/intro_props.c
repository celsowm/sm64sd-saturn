#include "intro_props.h"
#include "render/background.h"
#include "stage_data.h"

#include "actors/lakitu.h"
#include "warp_pipe.h"

#define ONE SAT_FX16_ONE
#define PN WARP_PIPE_VERTEX_COUNT
#define PF WARP_PIPE_FACE_COUNT
#define PT WARP_PIPE_TEXTURE_COUNT

static sat_vec3_t pv[PN] __attribute__((section(".wram_l"),aligned(4)));
static sat_vec3_t pw[PN] __attribute__((section(".wram_l"),aligned(4)));
static sat_projected_vertex_t pp[PN] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t pi[PF*4u] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t pm[PF] __attribute__((section(".wram_l"),aligned(4)));
static sat_vdp1_texture_t pt[PT] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_t pmat[PT] __attribute__((section(".wram_l"),aligned(4)));
static sm64ds_background_t pipe_prop;
static uint8_t pipe_visible;

void stage_intro_props_init(void) {
    sm64ds_lakitu_init();
    const sm64ds_background_buffers_t buffers={pv,pi,pt,pmat,pm,PN,PF,PT};
    SAT_PANIC_IF_ERROR(sm64ds_background_init(&pipe_prop,&warp_pipe_model,&buffers));
    pipe_prop.instance.pass=SM64DS_ACTOR_PASS;
    pipe_prop.instance.cull_backfaces=SAT_SCENE3D_CULL_SCREEN;
}

void stage_intro_props_update(const stage_intro_frame_t *frame) {
    if (!frame) return;
    pipe_visible=frame->pipe_visible;
    sm64ds_lakitu_update(frame);
    if (pipe_visible) {
        sat_model_transform3d_t transform;
        sat_model_transform3d_identity(&transform);
        transform.position=frame->pipe_position;
        transform.scale=(sat_vec3_t){ONE/2,ONE/2,ONE/2};
        SAT_PANIC_IF_ERROR(sat_model_transform3d_matrix(&transform,&pipe_prop.world));
    }
}

void stage_intro_props_submit(sat_scene_t *scene) {
    if (pipe_visible)
        SAT_PANIC_IF_ERROR(sat_scene_submit_instance(scene,&pipe_prop.instance,
            SAT_SCENE3D_SLOT_INHERIT,pp,pw));
    sm64ds_lakitu_submit(scene);
}

uint32_t stage_intro_props_vram_bytes(void) {
    return sm64ds_lakitu_vram_bytes()+sat_model_vram_estimate_bytes(&warp_pipe_model);
}

uint16_t stage_intro_props_frame_count(void) {
    return sm64ds_lakitu_frame_count();
}
