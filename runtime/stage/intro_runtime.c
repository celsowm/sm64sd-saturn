#include "intro_runtime.h"
#include "intro.h"
#include "intro_audio.h"
#include "intro_props.h"
#include "../render/background.h"
#include <saturn/app.h>
#include <saturn/core.h>
#include <saturn/exec.h>
#include <saturn/vdp2_color_offset.h>
#include <saturn/vdp2_layers.h>
#include <limits.h>
#include "stage_data.h"

static stage_intro_t intro __attribute__((section(".wram_l"),aligned(4)));
static int16_t fade_current=1000;
static uint8_t intro_available;

static void set_fade(int16_t value) {
    if (value<-255) value=-255;
    if (value>255) value=255;
    if (value==fade_current) return;
    fade_current=value;
    const sat_vdp2_color_offset_t offset={value,value,value};
    (void)sat_vdp2_color_offset_set(SAT_VDP2_COLOR_OFFSET_A,&offset);
}
void stage_intro_runtime_begin(uint8_t available,uint8_t requested) {
    intro_available=available?1u:0u;
    if (!intro_available) {
        intro.active=0u;
        return;
    }
    if (requested) {
        stage_intro_begin(&intro);
        SAT_PANIC_IF_ERROR(sat_vdp2_color_offset_enable(
            SAT_VDP2_LAYER_ALL,SAT_VDP2_COLOR_OFFSET_A));
        set_fade(255);
        (void)sat_vdp2_layers_commit();
    }
}

uint8_t stage_intro_runtime_active(void) {
    return intro_available?intro.active:0u;
}

uint32_t stage_intro_runtime_vram_bytes(void) {
    return stage_intro_runtime_active()?stage_intro_props_vram_bytes():0u;
}

void stage_intro_runtime_init(sat_cd_block_t *block,sat_cd_device_t *device,
                              sat_cdfs_volume_t *volume) {
    if (intro.active) {
        stage_intro_props_init();
        stage_intro_audio_init(block,device,volume);
    }
}

static void finish(const stage_intro_runtime_context_t *context) {
    if (!intro.active) return;
    intro.active=0u;
    stage_intro_audio_finish();
    (void)sat_vdp2_color_offset_disable(SAT_VDP2_LAYER_ALL);
    (void)sat_vdp2_layers_commit();
    sm64ds_player_reset(context->player);
    *context->heading_yaw=context->spawn_yaw;
    *context->yaw_view=context->spawn_yaw;
    *context->view_choice=0;
    *context->facing=context->spawn_facing;
    *context->close_camera=1;
    *context->clip=0u;
    *context->anim_time=0;
    *context->paused=0;
}

uint8_t stage_intro_runtime_advance(const stage_intro_runtime_context_t *context,
                                    uint32_t elapsed,uint8_t skip) {
    if (!intro_available) return 0u;
    if (!intro.active) return 0u;
    stage_intro_audio_update();
    if (stage_intro_advance(&intro,elapsed,skip,stage_intro_props_frame_count()))
        return 1u;
    finish(context);
    return 0u;
}

uint8_t stage_intro_runtime_sample(const stage_intro_runtime_context_t *context) {
    if (!intro_available || !intro.active) return 1u;
    stage_intro_frame_t frame;
    stage_intro_sample(&intro,context->player_spawn,context->close_cam_dist,&frame);
    set_fade(frame.fade);
    if (frame.play_whoosh)
        stage_intro_audio_play(STAGE_INTRO_SFX_WHOOSH,225u);
    if (frame.play_pipe)
        stage_intro_audio_play(STAGE_INTRO_SFX_PIPE,245u);
    context->view->eye=frame.camera_eye;
    context->view->target=frame.camera_target;
    SAT_PANIC_IF_ERROR(sat_camera3d_update(context->view));
    (void)sat_vdp2_layers_commit();
    stage_intro_props_update(&frame);
    context->player->feet=frame.player_feet;
    *context->facing=180;
    *context->clip=frame.player_clip;
    *context->anim_time=frame.player_anim_time;
    return frame.player_visible;
}

void stage_intro_runtime_submit(sat_scene_t *scene) {
    if (!stage_intro_runtime_active()) return;
    stage_intro_props_submit(scene);
}
