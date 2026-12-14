#pragma once

#include <saturn/cd_mount.h>
#include <saturn/scene.h>
#include "../camera/controller.h"
#include "../player/player.h"

typedef struct {
    sm64ds_player_t *player;
    sat_camera3d_t *view;
    const sat_vec3_t *player_spawn;
    int16_t close_cam_dist;
    int *heading_yaw;
    int *yaw_view;
    uint8_t *view_choice;
    int *facing;
    int *close_camera;
    int *paused;
    uint16_t *clip;
    int32_t *anim_time;
    int spawn_yaw;
    int spawn_facing;
} stage_intro_runtime_context_t;

void stage_intro_runtime_begin(uint8_t available,uint8_t requested);
uint8_t stage_intro_runtime_active(void);
uint32_t stage_intro_runtime_vram_bytes(void);
void stage_intro_runtime_init(sat_cd_block_t *block,sat_cd_device_t *device,
                              sat_cdfs_volume_t *volume);
uint8_t stage_intro_runtime_advance(const stage_intro_runtime_context_t *context,
                                    uint32_t elapsed,uint8_t skip);
uint8_t stage_intro_runtime_sample(const stage_intro_runtime_context_t *context);
void stage_intro_runtime_submit(sat_scene_t *scene);
