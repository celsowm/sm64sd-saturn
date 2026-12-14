#pragma once
#include "descriptor.h"

typedef struct {
    uint8_t fade;
    const stage_warp_t *target;
} stage_transition_t;

void stage_transition_init(stage_transition_t *);
void stage_transition_begin(stage_transition_t *,const stage_warp_t *);
uint8_t stage_transition_advance(stage_transition_t *);
void stage_transition_reset(stage_transition_t *);
void stage_transition_draw(stage_transition_t *);
const stage_warp_t *stage_transition_target(const stage_transition_t *);
