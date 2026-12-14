#ifndef SM64DS_STAGE_CONTROLS_H
#define SM64DS_STAGE_CONTROLS_H

#include <stdint.h>
#include <saturn/input.h>
#include "descriptor.h"
#include "transition.h"
#include "../camera/controller.h"

typedef struct {
    const stage_desc_t *stage;
    camera_controller_t *camera_state;
    stage_transition_t *transition;
    int *paused;
    uint8_t *pause_selection;
    uint16_t *jump_pending;
    void (*reset_player)(void);
} stage_controls_context_t;

uint8_t stage_controls_update(const stage_controls_context_t *context,
                              const sat_pad_state_t *pad, uint8_t intro_active);

#endif
