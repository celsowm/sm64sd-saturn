#pragma once

#include <saturn/math3d.h>

typedef struct {
    uint32_t ticks;
    uint32_t accumulator;
    int32_t lakitu_anim;
    uint8_t sfx_flags;
    uint8_t active;
} stage_intro_t;

typedef struct {
    sat_vec3_t camera_eye;
    sat_vec3_t camera_target;
    sat_vec3_t lakitu_position;
    sat_vec3_t pipe_position;
    sat_vec3_t player_feet;
    int32_t lakitu_yaw;
    int32_t lakitu_anim;
    int32_t player_anim_time;
    int16_t fade;
    uint8_t player_clip;
    uint8_t player_visible;
    uint8_t pipe_visible;
    uint8_t lakitu_visible;
    uint8_t play_whoosh;
    uint8_t play_pipe;
} stage_intro_frame_t;

void stage_intro_begin(stage_intro_t *intro);
uint8_t stage_intro_advance(stage_intro_t *intro,uint32_t elapsed_ms,uint8_t skip,
                            uint16_t lakitu_frame_count);
void stage_intro_sample(stage_intro_t *intro,const sat_vec3_t *spawn,
                        int32_t close_cam_distance,stage_intro_frame_t *frame);
