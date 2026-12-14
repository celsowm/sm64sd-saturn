#include "transition.h"
#include "../ui/loading.h"
#include <saturn/vdp1.h>
#include "stage_data.h"

/* The loading screen's fonts are bulky (three 8x8 fonts); keep them in Low
 * WRAM except on chunk-heavy stages whose Low WRAM is already full. */
#if defined(STAGE_CHUNK_CAP) && STAGE_CHUNK_CAP <= 96u
#define TRANSITION_LOADING_WRAM __attribute__((section(".wram_l"),aligned(4)))
#else
#define TRANSITION_LOADING_WRAM
#endif

static loading_screen_t loading TRANSITION_LOADING_WRAM;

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
    /* Cap at 75%: the disc read in stage_flow_execute_warp is the rest. */
    uint16_t percent=(uint16_t)(((uint32_t)(t->fade-3u)*75u)/19u);
    if (percent>100u) percent=100u;
    loading_screen_draw(&loading,"NOW LOADING",
                         loading_stage_label(t->target?t->target->bin:0),percent);
}

const stage_warp_t *stage_transition_target(const stage_transition_t *t) {
    return t?t->target:0;
}
