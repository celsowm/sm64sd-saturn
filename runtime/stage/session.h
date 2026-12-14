#pragma once

#include <stdint.h>
#include "descriptor.h"
#include "../player/player.h"

typedef struct {
    const stage_desc_t *stage;
    sm64ds_player_t *player;
    int32_t *spawn_floor_ceiling;
    int *spawn_yaw;
    int *spawn_facing;
    int *close_camera;
    uint8_t *stars;
    uint32_t *star_bits;
} stage_session_context_t;

/* Read the exec handoff and apply the selected stage entrance and save state.
 * Returns nonzero when the intro entrance was requested. */
uint8_t stage_session_begin(const stage_session_context_t *context);
