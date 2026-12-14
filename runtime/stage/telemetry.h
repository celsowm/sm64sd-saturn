#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include "descriptor.h"
#include "../player/player.h"

typedef struct {
    uint32_t magic,frames,ticks,jumps,landings,wall_hits,resets;
    int32_t x,y,z,velocity_y,camera_x,camera_y,camera_z;
    int32_t target_x,target_y,target_z;
    uint32_t grounded,clip,commands,skipped,faces,paused;
    uint32_t culled,clipped,fallback;
    uint32_t sky_clip_candidates,castle_clip_candidates,body_clip_candidates,head_clip_candidates;
    uint32_t texture_arena_initial,texture_arena_remaining,texture_estimate;
    uint32_t health,max_health,dead,coins,star_bits;
    uint32_t boss_hp,boss_state,boss_held;
    int32_t boss_x,boss_y,boss_z;
    int32_t requested_yaw,actual_camera_yaw,camera_clearance;
    int32_t mario_facing,camera_fov_y;
    uint32_t climbing,climb_count,water_plane_faces;
} stage_telemetry_t;

typedef struct {
    const sm64ds_player_t *player;
    const sat_camera3d_t *view;
    const sat_scene_stats_t *scene;
    const stage_desc_t *stage;
    uint32_t star_bits;
    uint16_t clip;
    int facing,paused;
} stage_telemetry_frame_t;

typedef enum {
    STAGE_TELEMETRY_SKY_CLIP_CANDIDATES,
    STAGE_TELEMETRY_CASTLE_CLIP_CANDIDATES,
    STAGE_TELEMETRY_BODY_CLIP_CANDIDATES,
    STAGE_TELEMETRY_HEAD_CLIP_CANDIDATES
} stage_telemetry_clip_counter_t;

extern volatile stage_telemetry_t g_sm64ds_castle_stats;

void stage_telemetry_set_texture_budget(uint32_t initial,uint32_t estimate);
void stage_telemetry_set_texture_remaining(uint32_t remaining);
void stage_telemetry_set_camera(int32_t requested_yaw,int32_t actual_yaw,
                                int32_t clearance);
void stage_telemetry_set_clip_candidates(stage_telemetry_clip_counter_t counter,
                                         uint32_t count);
void stage_telemetry_set_water_plane_faces(uint32_t count);
void stage_telemetry_capture_frame(const stage_telemetry_frame_t *frame);
int32_t stage_telemetry_camera_clearance(void);
uint32_t stage_telemetry_texture_remaining(void);
