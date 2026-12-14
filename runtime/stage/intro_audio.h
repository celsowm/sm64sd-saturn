#pragma once

#include <stdint.h>
#include <saturn/cd_mount.h>

typedef enum {
    STAGE_INTRO_SFX_WHOOSH,
    STAGE_INTRO_SFX_PIPE
} stage_intro_sfx_t;

void stage_intro_audio_init(sat_cd_block_t *cd_block,
                            sat_cd_device_t *cd_device,
                            sat_cdfs_volume_t *volume);
void stage_intro_audio_update(void);
void stage_intro_audio_play(stage_intro_sfx_t sound,uint16_t volume);
void stage_intro_audio_finish(void);
