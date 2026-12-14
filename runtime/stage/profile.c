#include "profile.h"

#include <limits.h>
#include <saturn/time.h>

volatile stage_profile_t g_sm64ds_castle_profile={.magic=0x50524f46};
static uint64_t profile_mark;

void stage_profile_init(uint32_t frequency_hz) {
    g_sm64ds_castle_profile.frequency_hz=frequency_hz;
    profile_mark=sat_time_ticks();
}

void stage_profile_lap(stage_profile_phase_t phase) {
    if ((uint32_t)phase>=STAGE_PROFILE_PHASE_COUNT) return;
    const uint64_t now=sat_time_ticks();
    const uint64_t delta=now>=profile_mark?now-profile_mark:0u;
    const uint32_t ticks=delta>UINT32_MAX?UINT32_MAX:(uint32_t)delta;
    profile_mark=now;
    g_sm64ds_castle_profile.sum[phase]+=ticks;
    if(ticks>g_sm64ds_castle_profile.max[phase])
        g_sm64ds_castle_profile.max[phase]=ticks;
}

void stage_profile_add_simulation_steps(uint32_t steps) {
    g_sm64ds_castle_profile.sim_steps+=steps;
    if(steps>g_sm64ds_castle_profile.max_sim_steps)
        g_sm64ds_castle_profile.max_sim_steps=steps;
}

void stage_profile_end_frame(uint32_t draw_waits,uint32_t draw_timeouts,
                             uint32_t late_swaps) {
    stage_profile_lap(STAGE_PROFILE_END);
    ++g_sm64ds_castle_profile.frames;
    g_sm64ds_castle_profile.vdp1_draw_waits=draw_waits;
    g_sm64ds_castle_profile.vdp1_draw_timeouts=draw_timeouts;
    g_sm64ds_castle_profile.vdp1_late_swaps=late_swaps;
}
