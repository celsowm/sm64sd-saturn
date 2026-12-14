#include "transition.h"
#include "../ui/loading.h"
#include <saturn/vdp1.h>

static loading_screen_t loading __attribute__((section(".wram_l"),aligned(4)));

void stage_transition_init(stage_transition_t *t) {
    t->fade=0;
    t->target=0;
    loading_screen_init(&loading);
}

void stage_transition_begin(stage_transition_t *t,const stage_warp_t *target) {
    if (!t || !target || t->fade) return;
    t->target=target;
    t->fade=1;
}

uint8_t stage_transition_advance(stage_transition_t *t) {
    if (!t || !t->fade) return 0;
    if (t->fade<23u) ++t->fade;
    return t->fade>=23u;
}

void stage_transition_reset(stage_transition_t *t) {
    if (!t) return;
    t->fade=0;
    t->target=0;
}

void stage_transition_draw(stage_transition_t *t) {
    if (!t || !t->fade) return;
    if (t->fade<3u) {
        sat_polygon_cmd_t cmd={
            .x={-160,160,160,-160},
            .y={-112,-112,112,112},
            .color=SAT_RGB555(0,0,0),
            .flags=SAT_SPRITE_FLAG_HALF_TRANSPARENT
        };
        SAT_PANIC_IF_ERROR(sat_vdp1_draw_polygon(&cmd));
        return;
    }
    uint16_t percent=(uint16_t)(((uint32_t)(t->fade-3u)*100u)/19u);
    if (percent>100u) percent=100u;
    loading_screen_draw(&loading,"NOW LOADING",
                         t->target?t->target->bin:"",percent);
}

const stage_warp_t *stage_transition_target(const stage_transition_t *t) {
    return t?t->target:0;
}
