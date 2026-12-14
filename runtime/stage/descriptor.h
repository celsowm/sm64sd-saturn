#pragma once

#include <stdint.h>
#include <saturn/math3d.h>
#include "paintings.h"
#include "props.h"
#include "rooms.h"
#include "chunks.h"
#include "support.h"
#include "water.h"

typedef struct {
    int32_t x, z, floor_ceiling;
    int16_t yaw, facing;
} stage_entrance_t;

typedef struct {
    int32_t min[3], max[3];
    const char *bin;
    uint8_t entrance, needs_air;
} stage_warp_t;

typedef struct {
    const char *name;
    uint8_t id, bg_rgb[3];
    int16_t default_cam_dist, close_cam_dist;
    int16_t far_cull;
    int32_t kill_y;
    uint8_t area_count, entrance_count, warp_count, pass_door_count;
    const stage_entrance_t *entrances;
    const stage_warp_t *warps;
    const stage_warp_t *course_return;
    const sat_vec3_t *pass_door_positions;
    const int16_t *pass_door_yaw_degrees;
    stage_paintings_asset_t *paintings;
    stage_props_asset_t *props;
    uint8_t intro_props_available;
    struct sm64ds_actor_kind *const *actors;
    uint8_t actor_count;
    const stage_rooms_data_t *rooms;
    const stage_chunks_data_t *chunks;
    const stage_support_data_t *support;
    const stage_water_data_t *water;
    uint8_t sky_available;
} stage_desc_t;
