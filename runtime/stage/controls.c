#include "controls.h"

#include "../ui/hud.h"
#include "../ui/pause_menu.h"

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif

uint8_t stage_controls_update(const stage_controls_context_t *c,
                              const sat_pad_state_t *pad, uint8_t intro_active) {
    if (!c || !c->stage || !pad || !c->camera_state || !c->paused ||
        !c->pause_selection || !c->jump_pending)
        return 0u;

    const uint8_t exit_available=(uint8_t)(c->stage->course_return!=0);
    if (intro_active) return exit_available;

    const pause_menu_action_t pause_action=pause_menu_update(
        c->paused,c->pause_selection,pad,exit_available);
#if !SM64DS_VISUAL_DIAGNOSTICS
    if (pause_action==PAUSE_MENU_EXIT_COURSE && c->transition &&
        c->transition->fade==0u)
        stage_transition_begin(c->transition,c->stage->course_return);
#else
    (void)pause_action;
#endif
    if (!*c->paused) {
        if ((pad->pressed&SAT_PAD_C) && c->reset_player) c->reset_player();
        if (pad->pressed&SAT_PAD_X) c->camera_state->high=!c->camera_state->high;
        if ((pad->pressed&SAT_PAD_Z) &&
            (pad->held&(SAT_PAD_L|SAT_PAD_R))!=(SAT_PAD_L|SAT_PAD_R))
            c->camera_state->recentre=1u;
        if (pad->pressed&SAT_PAD_Y) sm64ds_hud_cycle_mode();
#if !SM64DS_VISUAL_DIAGNOSTICS
        if (c->stage->warp_count && c->transition && c->transition->fade==0u &&
            (pad->held&(SAT_PAD_L|SAT_PAD_R))==(SAT_PAD_L|SAT_PAD_R) &&
            (pad->pressed&SAT_PAD_Z))
            stage_transition_begin(c->transition,&c->stage->warps[0]);
#endif
    }
    if (!*c->paused && pause_action!=PAUSE_MENU_RESUMED)
        *c->jump_pending|=pad->pressed&SAT_PAD_A;
    return exit_available;
}
