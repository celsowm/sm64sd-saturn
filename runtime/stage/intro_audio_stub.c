#include "intro_audio.h"

void stage_intro_audio_init(sat_cd_block_t *cd_block,
                            sat_cd_device_t *cd_device,
                            sat_cdfs_volume_t *volume) {
    (void)cd_block;(void)cd_device;(void)volume;
}

void stage_intro_audio_update(void) {
}

void stage_intro_audio_play(stage_intro_sfx_t sound,uint16_t volume) {
    (void)sound;(void)volume;
}

void stage_intro_audio_finish(void) {
}
