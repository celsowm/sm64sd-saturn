#pragma once

#include <stdint.h>
#include "descriptor.h"

/* Return the first stage warp that contains the player. Air-required entries
 * only match while Mario is airborne; entries stay inactive for the first
 * 45 simulation ticks after spawn. */
const stage_warp_t *stage_warp_find(const stage_desc_t *stage,
                                    const int32_t position[3],
                                    uint8_t grounded, uint32_t ticks);
