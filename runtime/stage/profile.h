#pragma once

#include <stdint.h>

typedef enum {
    STAGE_PROFILE_VBLANK,
    STAGE_PROFILE_SIM,
    STAGE_PROFILE_SKIN,
    STAGE_PROFILE_CAMERA,
    STAGE_PROFILE_BEGIN,
    STAGE_PROFILE_SKY,
    STAGE_PROFILE_CASTLE,
    STAGE_PROFILE_PROPS,
    STAGE_PROFILE_ACTOR,
    STAGE_PROFILE_SUPPORT,
    STAGE_PROFILE_FLUSH,
    STAGE_PROFILE_HUD,
    STAGE_PROFILE_END,
    STAGE_PROFILE_PHASE_COUNT
} stage_profile_phase_t;

typedef struct {
    uint32_t magic,frequency_hz,frames,sim_steps,max_sim_steps;
    uint32_t vdp1_draw_waits,vdp1_draw_timeouts,vdp1_late_swaps;
    uint32_t sum[STAGE_PROFILE_PHASE_COUNT],max[STAGE_PROFILE_PHASE_COUNT];
} stage_profile_t;

extern volatile stage_profile_t g_sm64ds_castle_profile;

void stage_profile_init(uint32_t frequency_hz);
void stage_profile_lap(stage_profile_phase_t phase);
void stage_profile_add_simulation_steps(uint32_t steps);
void stage_profile_end_frame(uint32_t draw_waits,uint32_t draw_timeouts,
                             uint32_t late_swaps);
