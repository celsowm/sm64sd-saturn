#include "flow.h"
#include "stage_audio.h"

#include <saturn/exec.h>
#include "transfer.h"
#include "../render/sky.h"
#include "../render/stage_chunks.h"

#ifndef SM64DS_VDP2_SKY
#define SM64DS_VDP2_SKY 0
#endif

void stage_flow_execute_warp(const stage_flow_warp_context_t *c) {
    const stage_handoff_t handoff={
        .magic=STAGE_HANDOFF_MAGIC,
        .entrance=c->target->entrance,
        .hud_mode=c->hud_mode,
        .close_camera=c->close_camera,
        .stars=c->stars,
        .star_bits=c->star_bits,
        .reserved=0u
    };
    stage_audio_suspend(); /* silence sequenced voices before the CD moves */
    const sat_result_t mounted=sat_cd_mount_default(c->cd_block,0,0,
        c->cd_device,0u,c->cd_volume);
    if (mounted==SAT_OK) {
#if SM64DS_VDP2_SKY
        if (c->stage->sky_available) sky_shutdown();
#endif
        render_stage_chunks_stop();
        (void)sat_exec(c->cd_volume,c->target->bin,&handoff,sizeof(handoff));
#if SM64DS_VDP2_SKY
        if (c->stage->sky_available) sky_init(c->view);
#endif
        render_stage_chunks_restart();
    }
    /* If this disc lacks the target overlay, keep the current stage playable. */
    stage_audio_resume();
    stage_transition_reset(c->transition);
}
