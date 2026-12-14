#pragma once
#include <saturn/scene.h>
#include "../player/player.h"

typedef struct {
    sat_camera3d_t view;
    int heading_yaw, yaw_view;
    uint8_t choice, smooth_valid;
    uint32_t steps;
    uint8_t high, recentre;
    int yaw_acc;
    uint8_t tick_yaw, tick_eye, swing_on, moving;
    int32_t prev_x, prev_z, swing_goal;
    sat_vec3_t previous_eye;
    int32_t previous_clearance;
    int last_good_yaw;
} camera_controller_t;

typedef struct {
    int32_t requested_yaw, actual_yaw, clearance;
} camera_telemetry_t;

extern const int16_t camera_offsets[8];

void camera_controller_update(camera_controller_t *,const sm64ds_player_t *,
                              const sm64ds_collision_t *,camera_telemetry_t *);
void camera_controller_follow(camera_controller_t *,const sm64ds_player_t *,
                              int facing,int moving);
