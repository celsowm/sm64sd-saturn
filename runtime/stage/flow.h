#pragma once

#include <saturn/cd_mount.h>
#include <saturn/scene.h>
#include "descriptor.h"
#include "transition.h"

typedef struct {
    const stage_warp_t *target;
    const stage_desc_t *stage;
    sat_cd_block_t *cd_block;
    sat_cd_device_t *cd_device;
    sat_cdfs_volume_t *cd_volume;
    stage_transition_t *transition;
    sat_camera3d_t *view;
    uint8_t hud_mode;
    uint8_t close_camera;
    uint8_t stars;
    uint8_t star_bits;
} stage_flow_warp_context_t;

void stage_flow_execute_warp(const stage_flow_warp_context_t *context);
