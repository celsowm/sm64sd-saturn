/* Playable local-ROM castle prototype (exterior + interior 1F). No render LOD in collision. */
#include <saturn/app.h>
#include <saturn/input.h>
#include <saturn/scene.h>
#include <saturn/skin3d.h>
#include <saturn/math2d.h>
#include <saturn/color.h>
#include <saturn/font.h>
#include <saturn/vdp1.h>
#include <saturn/time.h>
#include <limits.h>
#include "render/skinning.h"
#include "render/shadow.h"
#include "render/background.h"
#include "render/bindings.h"
#include "render/stage_assets.h"
#include "actors/actor.h"
#include "actors/player_render.h"
#include "actors/transform.h"
#include "actors/system.h"
#include "player/player.h"
#include "world/water_tint.h"
#include "render/painter.h"
#include "render/sky.h"
#include "render/support_order.h"
#include "render/stage_geometry.h"
#include "render/stage_terrain.h"
#include "render/chunks.h"
#include "render/diagnostics.h"
#include "stage/transition.h"
#include "stage/warps.h"
#include "stage/flow.h"
#include "stage/session.h"
#include "stage/water_plane.h"
#include "stage/props.h"
#include "stage/rooms.h"
#include "stage/doors.h"
#include "stage/paintings.h"
#include "stage/simulation.h"
#include "stage/intro_runtime.h"
#include "stage/stage_audio.h"
#include "stage/profile.h"
#include "stage/telemetry.h"
#include "stage/frame_metrics.h"
#include "stage/controls.h"
#include "camera/controller.h"
#include "ui/hud.h"
#include "mario_preview.h"
#include "mario_head.h"
#include "stage_data.h"
#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_DIAG_OBJECTS
#define SM64DS_DIAG_OBJECTS 15
#endif
#ifndef SM64DS_DIAG_WALL_FIXTURE
#define SM64DS_DIAG_WALL_FIXTURE 0
#endif
#ifndef SM64DS_DIAG_FACE_IDS
#define SM64DS_DIAG_FACE_IDS 0
#endif
#ifndef SM64DS_DIAG_CASTLE_FACE_IDS
#define SM64DS_DIAG_CASTLE_FACE_IDS 0
#endif
#ifndef SM64DS_DIAG_SOLID
#define SM64DS_DIAG_SOLID 0
#endif
#ifndef SM64DS_DIAG_FAR_DEPTH_COUNT
#define SM64DS_DIAG_FAR_DEPTH_COUNT 0
#endif
#ifndef SM64DS_DIAG_SHOW_UI
#define SM64DS_DIAG_SHOW_UI 0
#endif
#ifndef SM64DS_VDP2_SKY
#define SM64DS_VDP2_SKY 0
#endif

#define ONE SAT_FX16_ONE
#if defined(SM64DS_PROPS_WRAM_LOW) && SM64DS_PROPS_WRAM_LOW
#define PROPS_WRAM __attribute__((section(".wram_l"),aligned(4)))
#else
#define PROPS_WRAM
#endif
#if STAGE_CHUNK_CAP <= 96u
#define STAGE_LOW_STATE __attribute__((section(".wram_l"),aligned(4)))
#else
#define STAGE_LOW_STATE
#endif
#define N MARIO_PREVIEW_VERTEX_COUNT
#define F MARIO_PREVIEW_FACE_COUNT
#define T MARIO_PREVIEW_TEXTURE_COUNT
#define J MARIO_PREVIEW_JOINT_COUNT
#define CN CASTLE_VERTEX_COUNT
#define CF CASTLE_FACE_COUNT
#define CT CASTLE_TEXTURE_COUNT
#define HN MARIO_HEAD_VERTEX_COUNT
#define HF MARIO_HEAD_FACE_COUNT
#define HT MARIO_HEAD_TEXTURE_COUNT
#define EXT_PROP_CAP CASTLE_TREE_COUNT
#define INT_PROP_CAP CASTLE_PAINTING_COUNT
#define ACTOR_CAP CASTLE_ACTOR_FACE_CAP
#define PROP_CAP (EXT_PROP_CAP + INT_PROP_CAP + ACTOR_CAP)
/* The Low WRAM face queue is a fixed 1 MiB region. Cap the total so large
 * courses (JRB ~4.8k faces) still link; the stage drops far chunks beyond
 * this. 2048 keeps the queue + projected cache + index scratch under budget. */
#define CAP_TOTAL (F+CF+HF+1u+PROP_CAP+(SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_WALL_FIXTURE ? 1 : 0))
#if CAP_TOTAL > 2048
#define CAP 2048u
#else
#define CAP CAP_TOTAL
#endif

static sat_vec3_t vertices[N],world_vertices[N];
static uint16_t indices[F*4] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t face_materials[F] __attribute__((section(".wram_l"),aligned(4)));
static sat_mesh_t mesh;
static sat_vdp1_texture_t textures[T] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_t materials[T] __attribute__((section(".wram_l"),aligned(4)));
static sat_projected_vertex_t projected[N];
static sat_scene3d_instance_t actor STAGE_LOW_STATE;
#if STAGE_CHUNK_CAP <= 96u
static sat_mat4_t actor_world __attribute__((section(".wram_l"),aligned(4)));
#else
static sat_mat4_t actor_world;
#endif
static sat_skeleton_pose_joint_t pose[J] STAGE_LOW_STATE;
static sat_vec3_t scales[J] STAGE_LOW_STATE;
static sat_mat4_t bones[J] STAGE_LOW_STATE;
static sat_aabb3_t bounds STAGE_LOW_STATE;
static sat_scene3d_face_t faces[CAP] __attribute__((section(".wram_l"),aligned(4)));
#if !SM64DS_VISUAL_DIAGNOSTICS
static sat_scene3d_projected_face_t projected_faces[CAP] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_program_t actor_prog_entries[T] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_program_t head_prog_entries[HT] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_programs_t actor_programs,head_programs;
static sat_scene3d_instance_binding_t actor_binding,head_binding;
#endif
/* Low WRAM: the High WRAM image also holds the dual-SH-2 runtime. */
static uint32_t keys[CAP] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t order[CAP] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene_t scene;
#if !SM64DS_VISUAL_DIAGNOSTICS
static render_support_order_state_t support_order_state;
static render_support_order_context_t support_order_context
    __attribute__((section(".wram_l"),aligned(4)));
static uint16_t support_segment_plane_end[STAGE_CHUNK_CAP]
    __attribute__((section(".wram_l"),aligned(4)));
#endif
/* Glyph descriptors only (VDP1 VRAM addresses), read when HUD text is drawn:
 * Work RAM Low, like the texture descriptors, to keep Work RAM High's stack
 * reserve. */
#if STAGE_CHUNK_CAP <= 96u
static sm64ds_background_t castle __attribute__((section(".wram_l"),aligned(4)));
#else
static sm64ds_background_t castle;
#endif
static render_stage_geometry_group_t room_geometry,chunk_geometry;
#if STAGE_CHUNK_CAP <= 96u
static stage_rooms_state_t stage_rooms __attribute__((section(".wram_l"),aligned(4)));
#else
static stage_rooms_state_t stage_rooms;
#endif
static uint8_t hud_chunks_drawn=0u;
/* Static castle geometry buffers are copied once at init; castle.world is
 * identity so cv[] is already world-space (no per-frame cw[] copy needed). */
static sat_vec3_t cv[CN] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t ci[CF*4] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t cm[CF] __attribute__((section(".wram_l"),aligned(4)));
/* Resident castle bindings are initialized once. Keep them in stock Low
 * WRAM so corrected material wrapping and detailed actor bakes fit High RAM. */
static sat_vdp1_texture_t ct[CT] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_t cmat[CT*2] __attribute__((section(".wram_l"),aligned(4)));
static sat_projected_vertex_t cp[CN] __attribute__((section(".wram_l"),aligned(4)));
#if STAGE_CHUNK_CAP <= 96u
static sm64ds_background_t head __attribute__((section(".wram_l"),aligned(4)));
#else
static sm64ds_background_t head;
#endif
static sat_vec3_t hv[HN],hw[HN];
/* Head mesh tables and textures are written once at setup, like ct/cmat. */
static uint16_t hi[HF*4] __attribute__((section(".wram_l"),aligned(4)));
static uint16_t hm[HF] __attribute__((section(".wram_l"),aligned(4)));
static sat_vdp1_texture_t ht[HT] __attribute__((section(".wram_l"),aligned(4)));
static sat_scene3d_material_t hmat[HT] __attribute__((section(".wram_l"),aligned(4)));
static sat_projected_vertex_t hp[HN];
static render_shadow_t mario_shadow STAGE_LOW_STATE;
static render_shadow_stats_t shadow_stats STAGE_LOW_STATE={0,100,0};
static uint16_t hud_paintings_drawn STAGE_LOW_STATE=0;
#if !SM64DS_VISUAL_DIAGNOSTICS
/* Must stay in High WRAM (not .wram_l) because sat_exec stages in Low WRAM. */
static sat_cd_block_t cd_block;
static sat_cd_device_t cd_device;
static sat_cdfs_volume_t cd_volume;
static stage_transition_t transition;
#endif
#if STAGE_CHUNK_CAP <= 96u
static int spawn_yaw_default __attribute__((section(".wram_l"),aligned(4)));
static int spawn_facing_default __attribute__((section(".wram_l"),aligned(4)));
#else
static int spawn_yaw_default;
static int spawn_facing_default;
#endif
#if STAGE_CHUNK_CAP <= 96u
static sm64ds_player_t player __attribute__((section(".wram_l"),aligned(4)));
#else
static sm64ds_player_t player;
#endif
static uint8_t g_stars STAGE_LOW_STATE;       /* stars collected this visit */
static uint32_t g_star_bits STAGE_LOW_STATE;  /* bit per course star collected (save bit) */
static uint8_t g_boss_defeated STAGE_LOW_STATE; /* boss hp hit 0 (star unlocked) */
#if defined(SM64DS_CAMERA_STATE_LOW) && SM64DS_CAMERA_STATE_LOW
static camera_controller_t camera_state __attribute__((section(".wram_l"),aligned(4)));
#elif STAGE_CHUNK_CAP <= 96u
static camera_controller_t camera_state __attribute__((section(".wram_l"),aligned(4)));
#else
static camera_controller_t camera_state;
#endif
#define camera (camera_state.view)
#define camera_yaw (camera_state.yaw_view)
#define camera_choice (camera_state.choice)
#define cam_smooth_valid (camera_state.smooth_valid)
#define cam_steps (camera_state.steps)
#define cam_high (camera_state.high)
#define cam_recentre (camera_state.recentre)
#if STAGE_CHUNK_CAP <= 96u
static int paused __attribute__((section(".wram_l"),aligned(4)));
static uint8_t pause_selection;
static int facing __attribute__((section(".wram_l"),aligned(4)))=180;
static int close_camera __attribute__((section(".wram_l"),aligned(4)));
#else
static int paused=0,facing=180,close_camera=0;
static uint8_t pause_selection;
#endif
/* The DS game (and its camera) steps at 30 Hz (one camera write per 33 ms
 * measured); the Saturn sim steps at 60 Hz, so every DS per-step rule runs
 * on alternate sim steps. */
static uint16_t clip STAGE_LOW_STATE=0;
static int32_t anim_time STAGE_LOW_STATE=0;
/* Debug HUD telemetry state: Y cycles 0=full, 1=compact, 2=off. */
static uint16_t hud_trees_drawn STAGE_LOW_STATE=0;
static uint16_t hud_signs_drawn STAGE_LOW_STATE=0;
static uint16_t hud_toads_drawn STAGE_LOW_STATE=0;
static uint16_t hud_doors_drawn STAGE_LOW_STATE=0;
static uint16_t hud_support_pushed STAGE_LOW_STATE=0;

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0
static render_diag_context_t diagnostic_context;
static void diagnostic_bind_engine_data(void) {
    diagnostic_context=(render_diag_context_t){
        .scene=&scene,.view=&camera_state.view,.castle=&castle,
        .castle_vertices=cv,.castle_indices=ci,.castle_projected=cp,
        .body_projected=projected,.body_indices=indices,.body_vertices=world_vertices,
        .head_projected=hp,.head_indices=hi,.head_vertices=hw,
#ifdef CASTLE_FACE_SOURCE_AVAILABLE
        .face_source=castle_face_source,
#endif
#ifdef CASTLE_FLAT_FACE_LIST_AVAILABLE
        .flat_faces=castle_flat_faces,.flat_face_count=CASTLE_FLAT_FACE_COUNT,
#endif
        .support_faces=stage_desc.support->plane_faces,
        .support_normals=stage_desc.support->plane_normals,
        .support_face_count=stage_desc.support->plane_count,
    };
    render_diag_bind(&diagnostic_context);
}
#endif

static stage_intro_runtime_context_t intro_context(void) {
    return (stage_intro_runtime_context_t){
        .player=&player,.view=&camera,.player_spawn=&player.spawn,
        .close_cam_dist=stage_desc.close_cam_dist,
        .heading_yaw=&camera_state.heading_yaw,.yaw_view=&camera_yaw,
        .view_choice=&camera_choice,.facing=&facing,.close_camera=&close_camera,
        .paused=&paused,.clip=&clip,.anim_time=&anim_time,
        .spawn_yaw=spawn_yaw_default,.spawn_facing=spawn_facing_default
    };
}

static void skin(void) {
    SAT_PANIC_IF_ERROR(render_skin_update(&mario_preview_skeleton,&mario_preview_skin,
        &mario_preview_clips[clip],&mario_preview_scale_clips[clip],anim_time,
        pose,scales,bones,J,&mesh,&bounds));
}
static void reset_view(void) {
    camera_state.heading_yaw=spawn_yaw_default;camera_yaw=spawn_yaw_default;camera_choice=0;cam_smooth_valid=0;
    camera_state.last_good_yaw=-1;
    facing=spawn_facing_default;anim_time=0;
    stage_rooms_reset(&stage_rooms);
}
static void reset(void) {
    sm64ds_player_reset(&player);
    reset_view();
}
static uint8_t stage_sky_visible(void) {
#if SM64DS_VISUAL_DIAGNOSTICS
    return (uint8_t)(stage_desc.sky_available && (SM64DS_DIAG_OBJECTS&1));
#else
    return stage_desc.sky_available;
#endif
}
static void submit_mario_shadow(void) {
    const uint8_t has_water=stage_desc.water && stage_desc.water->plane_available;
    const int32_t water_y=has_water?stage_desc.water->surface_y:INT32_MIN;
    const uint16_t submerged_pass=has_water?SM64DS_FAR_WATER_PASS:SM64DS_ACTOR_PASS;
    SAT_PANIC_IF_ERROR(render_shadow_submit(&mario_shadow,&scene,&castle_collision,
        &player,&camera,water_y,SM64DS_ACTOR_PASS,submerged_pass,&shadow_stats));
}

int main(void) {
    const sat_video_config_t video={320,224,SAT_VIDEO_AUTO,0};
    SAT_PANIC_IF_ERROR(sat_init(&video));
    /* This scene takes several fields to draw. Keep the completed picture
     * visible until VDP1 reaches END instead of swapping a partial list. */
    SAT_PANIC_IF_ERROR(sat_vdp1_set_frame_mode(SAT_VDP1_FRAME_ON_SUBMIT));
    int32_t spawn_floor_ceiling=0;
    const stage_session_context_t session_context={
        .stage=&stage_desc,.player=&player,
        .spawn_floor_ceiling=&spawn_floor_ceiling,
        .spawn_yaw=&spawn_yaw_default,.spawn_facing=&spawn_facing_default,
        .close_camera=&close_camera,.stars=&g_stars,.star_bits=&g_star_bits
    };
    const uint8_t intro_requested=stage_session_begin(&session_context);
    stage_intro_runtime_begin(stage_desc.intro_props_available,intro_requested);
    uint32_t bytes=sat_model_vram_estimate_bytes(&mario_preview_model)+
        sat_model_vram_estimate_bytes(&castle_model)+
        sat_model_vram_estimate_bytes(&mario_head_model)+
        render_shadow_vram_bytes();
    bytes+=stage_props_vram_bytes(stage_desc.props);
    bytes+=stage_intro_runtime_vram_bytes();
    bytes+=stage_paintings_vram_bytes(stage_desc.paintings);
    const uint32_t font_bytes=SM64DS_HUD_FONT_BYTES;
    const uint32_t arena_free=sat_vdp1_vram_free_bytes();
    stage_telemetry_set_texture_budget(arena_free,bytes+font_bytes);
    /* Font glyphs occupy individual 8x8 indexed textures in the same arena.
     * Leave room for alignment and future small runtime allocations. */
    if ((uint64_t)bytes+font_bytes+2048u>arena_free) SAT_PANIC_IF_ERROR(SAT_ERR_CAPACITY);
    const sm64ds_player_render_buffers_t player_render_buffers={
        .vertices=vertices,.vertex_capacity=N,.indices=indices,.face_capacity=F,
        .textures=textures,.texture_capacity=T,.materials=materials,
        .face_materials=face_materials
    };
    const sm64ds_background_buffers_t cb={cv,ci,ct,cmat,cm,CN,CF,CT};
    const sm64ds_background_buffers_t hb={hv,hi,ht,hmat,hm,HN,HF,HT};
    const render_stage_assets_context_t assets_context={
        .player_model=&mario_preview_model,.player_buffers=&player_render_buffers,
        .player_mesh=&mesh,.castle_model=&castle_model,.castle=&castle,
        .castle_buffers=&cb,.castle_face_alpha=castle_polygon_alpha,
        .castle_double_sided_faces=castle_double_sided,
        .castle_materials=cmat,.castle_face_materials=cm,
        .castle_material_capacity=CT*2u,.head_model=&mario_head_model,
        .head=&head,.head_buffers=&hb,.player_instance=&actor,
        .player_world=&actor_world
    };
    SAT_PANIC_IF_ERROR(render_stage_assets_init(&assets_context));
    const render_stage_geometry_context_t geometry_context={
        .stage=&stage_desc,.castle_mesh=&castle.mesh,.castle_instance=&castle.instance,
        .scene=&scene,.view=&camera_state.view,.castle_vertices=cv,.castle_indices=ci,
        .face_materials=cm,.double_sided_faces=castle_double_sided,
        .materials=cmat,.material_count=CT*2,
        .projected_vertices=cp,.face_queue=faces,
        .projected_capacity=CAP,.projected_vertex_count=CN
    };
    render_stage_geometry_meshes_init(&geometry_context,&room_geometry,&chunk_geometry);
    SAT_PANIC_IF_ERROR(render_shadow_init(&mario_shadow));
    stage_water_init();
    if (stage_desc.props)
        SAT_PANIC_IF_ERROR(stage_props_init(stage_desc.props));
    if (stage_desc.actor_count)
        SAT_PANIC_IF_ERROR(sm64ds_actor_system_init(stage_desc.actors,
                                                    stage_desc.actor_count));
    if (stage_desc.paintings)
        SAT_PANIC_IF_ERROR(stage_paintings_init(stage_desc.paintings));
#if SM64DS_VISUAL_DIAGNOSTICS
    if (SM64DS_DIAG_CLIP >= MARIO_PREVIEW_CLIP_COUNT || SM64DS_DIAG_FRAME < 0 ||
        SM64DS_DIAG_FRAME >= mario_preview_clips[SM64DS_DIAG_CLIP].frame_count)
        SAT_PANIC_IF_ERROR(SAT_ERR_INVALID_ARG);
    sat_scene3d_instance_t *castle_segments=0;
    uint8_t castle_segment_count=0u;
    if (stage_desc.rooms) {
        castle_segments=room_geometry.instances;
        castle_segment_count=room_geometry.count;
    } else if (stage_desc.chunks && stage_desc.chunks->count>1u) {
        castle_segments=chunk_geometry.instances;
        castle_segment_count=chunk_geometry.count;
    }
    const render_diag_scene_context_t diagnostic_scene={
        .actor=&actor,.castle=&castle.instance,.head=&head.instance,
        .body_materials=materials,.castle_materials=cmat,.head_materials=hmat,
        .body_face_materials=face_materials,.castle_face_materials=cm,
        .castle_segments=castle_segments,.body_material_count=T,
        .castle_material_count=CT*2u,.head_material_count=HT,
        .castle_segment_count=castle_segment_count
    };
    render_diag_prepare_scene(&diagnostic_scene);
#endif
        SAT_PANIC_IF_ERROR(sat_scene_init(&scene,faces,keys,order,CAP));
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0
        diagnostic_bind_engine_data();
#endif
#if !SM64DS_VISUAL_DIAGNOSTICS
        SAT_PANIC_IF_ERROR(sat_scene3d_faces_use_projected_storage(&scene.faces,projected_faces,CAP));
        render_stage_geometry_bind(&geometry_context,&room_geometry,&chunk_geometry);
    SAT_PANIC_IF_ERROR(render_instance_bind(&actor,actor_prog_entries,
                                            &actor_programs,&actor_binding));
    SAT_PANIC_IF_ERROR(render_instance_bind(&head.instance,head_prog_entries,
                                            &head_programs,&head_binding));
#endif
    sm64ds_hud_init();
#if !SM64DS_VISUAL_DIAGNOSTICS
    /* Prepare the transition font and CRAM bank before gameplay begins. */
    stage_transition_init(&transition);
#endif
#if !SM64DS_VISUAL_DIAGNOSTICS
    stage_intro_runtime_init(&cd_block,&cd_device,&cd_volume);
#endif
    stage_telemetry_set_texture_remaining(sat_vdp1_vram_free_bytes());
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FIXED_CAMERA
    player.spawn.x=SM64DS_DIAG_X*ONE;
    player.spawn.z=SM64DS_DIAG_Z*ONE;
    spawn_floor_ceiling=SM64DS_DIAG_FLOOR_CEILING*ONE;
#endif
    int32_t floor;
    if(!sm64ds_floor(&castle_collision,player.spawn.x,player.spawn.z,spawn_floor_ceiling,&floor))
        SAT_PANIC_IF_ERROR(SAT_ERR_INVALID_ARG);
    player.spawn.y=floor;reset();
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FIXED_CAMERA && SM64DS_DIAG_ORBIT_PLAYER
    camera_state.heading_yaw=((SM64DS_DIAG_YAW%360)+360)%360;
#endif
    /* The actor origin must not track the animated lowest vertex: doing so
     * cancels foot lift and moves the whole body (including the head) as
     * the pose changes. Calibrate once using the initial idle pose. */
    skin();
    const int32_t idle_ground_y=bounds.center.y-bounds.half.y;
    camera.up=(sat_vec3_t){0,ONE,0};
#if SM64DS_VISUAL_DIAGNOSTICS
    camera.fov_y=SM64DS_DIAG_FOV_Y*ONE;
#else
    camera.fov_y=46*ONE;   /* the DS camera's fixed vertical FOV */
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_DS_ASPECT
    camera.aspect=sat_fx16_div(256*ONE,192*ONE);
#else
    camera.aspect=sat_fx16_div(320*ONE,224*ONE);camera.near_z=ONE;camera.far_z=1600*ONE;
#endif
    camera.near_z=ONE;camera.far_z=1600*ONE;
    if (stage_sky_visible()) sky_init(&camera);
    uint32_t previous=sat_time_ms(),accumulator=0;
    uint16_t jump_pending=0;
    uint8_t prev_transition_fade=0;
    stage_frame_metrics_t frame_metrics={0};
    stage_simulation_t simulation_state={
        .player=&player,.collision=&castle_collision,.controller=&camera_state,
        .stage=&stage_desc,.facing=&facing,.clip=&clip,.anim_time=&anim_time,
        .stars=&g_stars,.star_bits=&g_star_bits,.boss_defeated=&g_boss_defeated,
        .swim_animations=(uint8_t)(MARIO_PREVIEW_CLIP_COUNT>=6)
    };
    stage_profile_init(sat_time_frequency_hz());
    while(1) {
        /* No VBlank wait: in SAT_VDP1_FRAME_ON_SUBMIT mode sat_end_frame
         * already waits for the previous list's swap before reusing its
         * VRAM, and a frame takes several fields of CPU work, so waiting
         * here only idled the CPU until the next field. */
        stage_profile_lap(STAGE_PROFILE_VBLANK);
        sat_pad_state_t pad={0};SAT_PANIC_IF_ERROR(sat_pad_poll(&pad));
        uint32_t now=sat_time_ms(),elapsed=now-previous;previous=now;
        if(elapsed>250)elapsed=250;
        int intro_mario_vis=1;
        const stage_intro_runtime_context_t intro_state=intro_context();
        if (stage_intro_runtime_active())
            (void)stage_intro_runtime_advance(&intro_state,elapsed,
                (uint8_t)((pad.pressed&SAT_PAD_START)!=0u));
#if !SM64DS_VISUAL_DIAGNOSTICS
        if (!stage_intro_runtime_active())
            stage_audio_init_lazy(&cd_block,&cd_device,&cd_volume);
#endif
        const stage_controls_context_t controls_context={
            .stage=&stage_desc,.camera_state=&camera_state,
#if !SM64DS_VISUAL_DIAGNOSTICS
            .transition=&transition,
#endif
            .paused=&paused,.pause_selection=&pause_selection,
            .jump_pending=&jump_pending,.reset_player=reset
        };
        const uint8_t course_exit_available=stage_controls_update(
            &controls_context,&pad,stage_intro_runtime_active());
        if(!stage_intro_runtime_active()) {
        if(!paused
#if !SM64DS_VISUAL_DIAGNOSTICS
           && transition.fade==0u
#endif
        ) {
            accumulator+=elapsed*60;
            uint32_t steps=0;
            while(accumulator>=1000) {
                uint8_t was_dead=player.dead;
                const sm64ds_player_t player_before=player;
                stage_simulation_step(&simulation_state,&pad,jump_pending!=0);
                stage_audio_observe(&player_before,&player,&simulation_state.hit);
                jump_pending=0;accumulator-=1000;++steps;
                if(was_dead && !player.dead) reset_view();   /* death finished: respawn view */
            }
            cam_steps=steps;
            if(player.feet.y<stage_desc.kill_y) reset();
            stage_profile_add_simulation_steps(steps);
        } else {accumulator=0;jump_pending=0;}
#if !SM64DS_VISUAL_DIAGNOSTICS
        if (transition.fade==0u) {
            const int32_t position[3]={player.feet.x,player.feet.y,player.feet.z};
            const stage_warp_t *target=stage_warp_find(
                &stage_desc,position,player.grounded,player.ticks);
            if (target) stage_transition_begin(&transition,target);
        }
        if (stage_transition_advance(&transition)) {
            /* Hold the loading screen ~20 frames before replacing the stage. */
            const stage_flow_warp_context_t flow={
                .target=stage_transition_target(&transition),.stage=&stage_desc,
                .cd_block=&cd_block,.cd_device=&cd_device,.cd_volume=&cd_volume,
                .transition=&transition,.view=&camera,
                .hud_mode=sm64ds_hud_mode(),.close_camera=(uint8_t)close_camera,
                .stars=g_stars,.star_bits=(uint8_t)(g_star_bits&0xFFu)
            };
            stage_flow_execute_warp(&flow);
        }
#endif
        }
#if !SM64DS_VISUAL_DIAGNOSTICS
        stage_audio_update((uint8_t)paused,pause_selection);
        if (transition.fade!=0u && prev_transition_fade==0u)
            stage_audio_warp();
        prev_transition_fade=(uint8_t)transition.fade;
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FIXED_CAMERA
        /* Reproduce the same state even when render cadence changes pad polls. */
        sm64ds_player_reset(&player);
#if SM64DS_DIAG_OVERRIDE_PLAYER_Y
        player.feet.y=SM64DS_DIAG_PLAYER_Y*ONE;
#endif
        player.grounded=1;player.velocity_y=0;
#if !SM64DS_DIAG_ORBIT_PLAYER
        camera_state.heading_yaw=((SM64DS_DIAG_YAW%360)+360)%360;
#endif
        close_camera=SM64DS_DIAG_CLOSE_CAMERA;
        facing=((SM64DS_DIAG_FACING%360)+360)%360;
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && !SM64DS_DIAG_LIVE_ANIMATION
        clip=SM64DS_DIAG_CLIP;
        anim_time=(int32_t)(((int64_t)SM64DS_DIAG_FRAME*ONE+29)/30);
#endif
        if (stage_intro_runtime_active())
            intro_mario_vis=stage_intro_runtime_sample(&intro_state);
        stage_profile_lap(STAGE_PROFILE_SIM);
        skin();
        stage_profile_lap(STAGE_PROFILE_SKIN);
        sm64ds_actor_transform(&player,facing,idle_ground_y,&actor_world);
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_GROUND_POSE
        /* Preserve positive foot lift, but don't sink a grounded pose below
         * the collision point. Airborne animation is not adjusted. */
        int32_t pose_low=bounds.center.y-bounds.half.y;
        if(player.grounded && pose_low<idle_ground_y)
            transform.position.y+=sat_fx16_mul(idle_ground_y-pose_low,transform.scale.y)+ONE/256;
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_GROUND_POSE
        if(player.grounded) {
            sat_vec3_t normal;int32_t floor;
            if(sm64ds_floor_normal(&castle_collision,player.feet.x,player.feet.z,
                                   player.feet.y+ONE/4,&floor,&normal) &&
               floor>=player.feet.y-ONE/4) {
                sat_vec3_t contact={player.feet.x,floor,player.feet.z};
                int32_t lift=sm64ds_ground_pose_lift(vertices,N,&actor_world,&contact,&normal);
                if(lift>0 && lift<=2*ONE) actor_world.m[7]+=lift;
            }
        }
#endif
        SAT_PANIC_IF_ERROR(sat_mat4_multiply(&head.world,&actor_world,&bones[15]));
        if (!stage_intro_runtime_active()) {
        camera_telemetry_t camera_stats;
        camera_controller_update(&camera_state,&player,&castle_collision,&camera_stats);
        stage_telemetry_set_camera(camera_stats.requested_yaw,
                                   camera_stats.actual_yaw,
                                   camera_stats.clearance);
        }
        water_tint_update(&castle_collision,&camera.eye);
        if (stage_desc.rooms)
            stage_rooms_update(&stage_rooms,stage_desc.rooms,&player.feet,(uint8_t)player.grounded,
                              &camera.eye,&camera.target);
        stage_profile_lap(STAGE_PROFILE_CAMERA);
#if !SM64DS_VDP2_SKY
        SAT_PANIC_IF_ERROR(sat_set_clear_color(SAT_RGB555(stage_desc.bg_rgb[0],stage_desc.bg_rgb[1],stage_desc.bg_rgb[2])));
#endif
        SAT_PANIC_IF_ERROR(sat_begin_frame());
#if !SM64DS_VISUAL_DIAGNOSTICS || SM64DS_DIAG_SHOW_UI
            const uint8_t hud_mode=sm64ds_hud_mode();
            uint16_t overlay_reserve=hud_mode==0u?180u:(hud_mode==1u?56u:4u);
        if (stage_intro_runtime_active()) overlay_reserve=32u;
#else
        uint16_t overlay_reserve=0u;
#endif
        SAT_PANIC_IF_ERROR(sat_scene_begin(&scene,&camera,camera.near_z,320,224,overlay_reserve));
        uint16_t previous_clipped=scene.faces.clipped_faces;
        stage_profile_lap(STAGE_PROFILE_BEGIN);
#if SM64DS_VDP2_SKY
        if (stage_sky_visible()) sky_update(&camera);
#endif
        stage_profile_lap(STAGE_PROFILE_SKY);
        stage_telemetry_set_clip_candidates(STAGE_TELEMETRY_SKY_CLIP_CANDIDATES,
            scene.faces.clipped_faces-previous_clipped);
        previous_clipped=scene.faces.clipped_faces;
        const render_stage_terrain_context_t terrain_context={
            .stage=&stage_desc,.scene=&scene,.view=&camera,
            .whole_stage=&castle.instance,.rooms=&room_geometry,
            .chunks=&chunk_geometry,.room_state=&stage_rooms,
            .projected_vertices=cp,.projected_capacity=CAP,
            .projected_vertex_count=CN,.overlay_reserve=overlay_reserve,
            .ticks=player.ticks,.intro_active=stage_intro_runtime_active(),
            .terrain_enabled=(uint8_t)(!SM64DS_VISUAL_DIAGNOSTICS ||
                                       (SM64DS_DIAG_OBJECTS&2)),
            .chunks_drawn=&hud_chunks_drawn
        };
        const render_stage_terrain_result_t terrain_result=
            render_stage_terrain_submit(&terrain_context);
        const uint16_t castle_first=terrain_result.face_first;
        const uint16_t castle_end=terrain_result.face_end;
        stage_telemetry_set_water_plane_faces(terrain_result.water_plane_faces);
        stage_telemetry_set_clip_candidates(STAGE_TELEMETRY_CASTLE_CLIP_CANDIDATES,
                                            terrain_result.clipped_faces);
        previous_clipped=scene.faces.clipped_faces;
#if !SM64DS_VISUAL_DIAGNOSTICS || (SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && (SM64DS_DIAG_GEOMETRIC_DEPTH || SM64DS_DIAG_PAIR_DEPTH || SM64DS_DIAG_SUPPORT_DEPTH))
        (void)castle_end;
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && !SM64DS_DIAG_GEOMETRIC_DEPTH && !SM64DS_DIAG_PAIR_DEPTH && !SM64DS_DIAG_SUPPORT_DEPTH
        render_diag_far(castle_first,scene.faces.count);
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_WALL_FIXTURE
        if(SM64DS_DIAG_OBJECTS&2) {
            /* Reproducible front wall for the recorded orbit pose. */
            const int left_x=SM64DS_DIAG_WALL_PARTIAL?-69:-75;
            const int left_z=SM64DS_DIAG_WALL_PARTIAL?392:383;
            const int right_x=SM64DS_DIAG_WALL_PARTIAL?-66:-61;
            const int right_z=SM64DS_DIAG_WALL_PARTIAL?396:403;
            const sat_quad3_t wall={.v={{left_x*ONE,8*ONE,left_z*ONE},{right_x*ONE,8*ONE,right_z*ONE},
                                       {right_x*ONE,45*ONE,right_z*ONE},{left_x*ONE,45*ONE,left_z*ONE}}};
            const sat_scene3d_material_t wall_material={.kind=SAT_SCENE3D_RGB,
                .rgb555=SAT_RGB555(31,0,31),.color_calc_slot=SAT_INDEXED_SOLID_OPAQUE};
            SAT_PANIC_IF_ERROR(sat_scene_submit_quad(&scene,&wall,&wall_material,SM64DS_ACTOR_PASS));
        }
#endif
        stage_profile_lap(STAGE_PROFILE_CASTLE);
        if (!SM64DS_VISUAL_DIAGNOSTICS ||
            ((SM64DS_DIAG_OBJECTS&2) && !SM64DS_DIAG_CASTLE_FACE_IDS && !SM64DS_DIAG_SOLID &&
             SM64DS_DIAG_FAR_DEPTH_COUNT==0))
        {
            uint32_t visible_areas=UINT32_MAX;
            if (stage_desc.rooms) visible_areas=stage_rooms.visible_mask;
            if (stage_desc.props) {
                const stage_props_t props={
                    .scene=&scene,.view=&camera,.asset=stage_desc.props,
                    .actors=stage_desc.actors,.actor_count=stage_desc.actor_count,
                    .visible_areas=visible_areas,
                    .trees_drawn=&hud_trees_drawn
                };
                stage_props_submit(&props);
            }
        if (stage_desc.actor_count)
            sm64ds_actor_system_draw(stage_desc.actors,stage_desc.actor_count,
                &scene,&camera.eye,&camera.target,&player.feet,CAP,visible_areas,
                &hud_signs_drawn,&hud_toads_drawn,&hud_doors_drawn);
        }
        if (stage_desc.paintings && (!SM64DS_VISUAL_DIAGNOSTICS ||
            ((SM64DS_DIAG_OBJECTS&2) && !SM64DS_DIAG_CASTLE_FACE_IDS && !SM64DS_DIAG_SOLID &&
             SM64DS_DIAG_FAR_DEPTH_COUNT==0)))
            stage_paintings_draw(stage_desc.paintings,&scene,
                &player.feet,&camera.eye,&camera.target,
                stage_desc.rooms?stage_rooms.visible_mask:UINT32_MAX,
                &hud_paintings_drawn);
        stage_intro_runtime_submit(&scene);
        stage_profile_lap(STAGE_PROFILE_PROPS);
#if !SM64DS_VISUAL_DIAGNOSTICS
        uint16_t shadow_first=scene.faces.count;
#endif
        if ((!SM64DS_VISUAL_DIAGNOSTICS ||
            ((SM64DS_DIAG_OBJECTS&4) && !SM64DS_DIAG_FACE_IDS && !SM64DS_DIAG_CASTLE_FACE_IDS &&
             !SM64DS_DIAG_SOLID && SM64DS_DIAG_FAR_DEPTH_COUNT==0))
            && (!stage_intro_runtime_active() || intro_mario_vis)
        )
            submit_mario_shadow();
#if !SM64DS_VISUAL_DIAGNOSTICS || (SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && (SM64DS_DIAG_PAIR_DEPTH || SM64DS_DIAG_SUPPORT_DEPTH))
        uint16_t actor_first=scene.faces.count;
#endif
        /* The VDP1 has no depth buffer: the water plane is one painter pass
         * between the far side of the surface and the near side. A swimming
         * Mario lies across it, so his faces wholly under the surface go to
         * the far pass and the water covers them, like the DS. Seen from
         * below, the roles swap: faces under the surface stay in front. */
        stage_water_split_actor(stage_desc.water,&camera,&actor,&head.instance);
        if ((!SM64DS_VISUAL_DIAGNOSTICS || (SM64DS_DIAG_OBJECTS&4))
            && (!stage_intro_runtime_active() || intro_mario_vis)
        )
            SAT_PANIC_IF_ERROR(sat_scene_submit_instance(&scene,&actor,SAT_SCENE3D_SLOT_INHERIT,projected,world_vertices));
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && SM64DS_DIAG_PAIR_DEPTH && !SM64DS_DIAG_SUPPORT_DEPTH
        uint16_t actor_end=scene.faces.count;
#endif
        stage_telemetry_set_clip_candidates(STAGE_TELEMETRY_BODY_CLIP_CANDIDATES,
            scene.faces.clipped_faces-previous_clipped);
        previous_clipped=scene.faces.clipped_faces;
        if ((!SM64DS_VISUAL_DIAGNOSTICS || (SM64DS_DIAG_OBJECTS&8)) &&
            (!stage_intro_runtime_active() || intro_mario_vis))
            SAT_PANIC_IF_ERROR(sat_scene_submit_instance(&scene,&head.instance,SAT_SCENE3D_SLOT_INHERIT,hp,hw));
        stage_telemetry_set_clip_candidates(STAGE_TELEMETRY_HEAD_CLIP_CANDIDATES,
            scene.faces.clipped_faces-previous_clipped);
        stage_profile_lap(STAGE_PROFILE_ACTOR);
#if !SM64DS_VISUAL_DIAGNOSTICS
        support_order_context=(render_support_order_context_t){
            .scene=&scene,.feet=&player.feet,.camera_eye=&camera.eye,
            .body_projected=projected,.head_projected=hp,
            .body_vertex_count=N,.head_vertex_count=HN,
            .world_vertices=cv,.world_projected=cp,.face_indices=ci,.face_count=CF,
            .plane_faces=stage_desc.support->plane_faces,
            .plane_normals=stage_desc.support->plane_normals,
            .plane_count=stage_desc.support->plane_count,
            .castle_first=castle_first,.castle_end=castle_end,
            .shadow_first=shadow_first,.actor_first=actor_first,.actor_end=scene.faces.count,
            .actor_group=(uint8_t)(255u-castle.instance.pass),
            .support_pushed=&hud_support_pushed,.segment_count=1u,
            .visible_segment_mask=UINT32_MAX,
            .floor_decals=stage_desc.support->floor_decals,
            .floor_decal_count=stage_desc.support->floor_decal_count,
        };
        if (stage_desc.rooms) {
            support_order_context.plane_segments=stage_desc.rooms->support_segments;
            support_order_context.segment_count=stage_desc.rooms->count;
            support_order_context.segment_queue_first=room_geometry.queue_first;
            support_order_context.segment_queue_end=room_geometry.queue_end;
            support_order_context.segment_vertex_first=stage_desc.rooms->vertex_first;
            support_order_context.use_visibility_mask=1u;
            support_order_context.visible_segment_mask=stage_rooms.visible_mask;
        }
        else if (stage_desc.chunks && stage_desc.chunks->count>1u) {
            support_order_context.plane_segments=stage_desc.chunks->support_segments;
            support_order_context.segment_count=stage_desc.chunks->count;
            support_order_context.segment_queue_first=chunk_geometry.queue_first;
            support_order_context.segment_queue_end=chunk_geometry.queue_end;
            support_order_context.segment_vertex_first=stage_desc.chunks->vertex_first;
            support_order_context.segment_bounds=stage_desc.chunks->bounds;
            support_order_context.skip_empty_segments=1u;
        }
        support_order_state.segment_plane_end=(stage_desc.chunks &&
            stage_desc.chunks->count>1u)?support_segment_plane_end:0;
        render_support_order_apply(&support_order_context,&support_order_state);
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && SM64DS_DIAG_SUPPORT_DEPTH
#if SM64DS_DIAG_SUPPORT_GUARD
        uint64_t support_started=sat_time_ticks();
#endif
        render_diag_support(castle_first,castle_end,actor_first,scene.faces.count);
#if SM64DS_DIAG_SUPPORT_GUARD
        uint64_t support_ended=sat_time_ticks();
        if(support_started && support_ended>=support_started) {
            uint64_t elapsed=support_ended-support_started;
            uint32_t ticks=elapsed>UINT32_MAX?UINT32_MAX:(uint32_t)elapsed;
            ++g_sm64ds_support_diag.profile_calls;
            g_sm64ds_support_diag.profile_ticks_sum+=ticks;
            g_sm64ds_support_diag.profile_ticks_last=ticks;
            if(ticks>g_sm64ds_support_diag.profile_ticks_max) g_sm64ds_support_diag.profile_ticks_max=ticks;
        }
#endif
#elif SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && SM64DS_DIAG_PAIR_DEPTH
        render_diag_pair(castle_first,castle_end,actor_first,actor_end,scene.faces.count);
#elif SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && SM64DS_DIAG_GEOMETRIC_DEPTH
        render_diag_geometric(castle_first,castle_end);
#endif
        stage_profile_lap(STAGE_PROFILE_SUPPORT);
        SAT_PANIC_IF_ERROR(sat_scene_flush_trusted(&scene));
        stage_profile_lap(STAGE_PROFILE_FLUSH);
        sat_scene_stats_t stats={0};sat_scene_stats(&scene,&stats);
        uint32_t cpu_ms=sat_time_ms()-now;
        sat_vdp1_frame_stats_t vdp1_fstats={0};
        sat_vdp1_frame_stats(&vdp1_fstats);
        const stage_frame_metrics_sample_t frame_sample=stage_frame_metrics_update(
            &frame_metrics,elapsed,cpu_ms,vdp1_fstats.late_swaps);
#if !SM64DS_VISUAL_DIAGNOSTICS || SM64DS_DIAG_SHOW_UI
        if (stage_intro_runtime_active()) {
            sm64ds_hud_draw_text(224,210,"START:SKIP");
        } else
        {
            const sm64ds_hud_frame_t hud={
                .player=&player,.camera_state=&camera_state,.view=&camera,
                .stats=&stats,.facing=facing,
                .camera_clearance=stage_telemetry_camera_clearance(),
                .floor_height=shadow_stats.floor_height,
                .fps=frame_sample.frames_per_second,
                .avg_ms=frame_sample.average_frame_ms,
                .avg_cpu_ms=frame_sample.average_cpu_ms,
                .late_delta=frame_sample.late_swap_delta,
                .texture_remaining=stage_telemetry_texture_remaining(),
                .clip=clip,.support_pushed=hud_support_pushed,
                .trees_drawn=hud_trees_drawn,.signs_drawn=hud_signs_drawn,
                .mode=sm64ds_hud_mode(),
                .talk_msg=simulation_state.hit.talk_msg,
                .talk_page=simulation_state.hit.talk_page,
                .paused=(uint8_t)paused,.floor_ok=shadow_stats.floor_ok,
                .camera_high=camera_state.high,.stars=g_stars,
                .show_props=(uint8_t)(stage_desc.props!=0),
                .chunks_drawn=hud_chunks_drawn,
                .show_chunks=(uint8_t)(stage_desc.chunks!=0),
                .rooms_drawn=stage_desc.rooms?stage_rooms.visible_count:0u,
                .current_room=stage_desc.rooms?stage_rooms.current:0u,
                .show_rooms=(uint8_t)(stage_desc.rooms!=0),
                .floor_ny_pct=shadow_stats.floor_ny_pct
            };
            sm64ds_hud_draw(&hud);
            if (paused)
                sm64ds_hud_draw_pause_menu(pause_selection,course_exit_available);
        }
#else
        (void)frame_sample;
#endif
#if !SM64DS_VISUAL_DIAGNOSTICS
        stage_transition_draw(&transition);
#endif
        const stage_telemetry_frame_t telemetry_frame={
            .player=&player,.view=&camera,.scene=&stats,.stage=&stage_desc,
            .star_bits=g_star_bits,.clip=clip,.facing=facing,.paused=paused
        };
        stage_telemetry_capture_frame(&telemetry_frame);
        stage_profile_lap(STAGE_PROFILE_HUD);
        SAT_PANIC_IF_ERROR(sat_end_frame());
        stage_profile_end_frame(vdp1_fstats.draw_waits,
                                vdp1_fstats.draw_timeouts,
                                vdp1_fstats.late_swaps);
    }
}
