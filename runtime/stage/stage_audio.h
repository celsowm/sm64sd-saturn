#pragma once

#include <stdint.h>
#include <saturn/cd_mount.h>
#include "actors/actor.h"
#include "player/player.h"

/* Stage audio: native music sequencing (converted DS sequences played by an
 * SH-2 sequencer over resident SCSP samples) plus resident PCM8 SFX, sharing
 * one sat_audio_init + CDFS mount into MUSIC.BIN/SFX.BIN (tools/
 * prepare_stage_music.py, tools/prepare_stage_sfx.py).
 *
 * Lifecycle: stage_audio_init_lazy() runs once, after the in-stage intro
 * finishes; stage_audio_update() is called once per frame (it also services
 * pause-menu sounds); stage_audio_observe() is called after every
 * simulation step; stage_audio_warp() marks a warp transition start;
 * suspend/resume bracket sat_exec warps. Everything is a no-op in
 * diagnostics builds and in stages built without the SM64DS_STAGE_MUSIC /
 * SM64DS_STAGE_SFX defines. */
void stage_audio_init_lazy(sat_cd_block_t *cd_block,
                           sat_cd_device_t *cd_device,
                           sat_cdfs_volume_t *volume);
void stage_audio_update(uint8_t paused, uint8_t pause_selection);
void stage_audio_observe(const sm64ds_player_t *before,
                         const sm64ds_player_t *after,
                         const sm64ds_actor_hit_t *hit);
void stage_audio_warp(void);
void stage_audio_suspend(void);
void stage_audio_resume(void);
