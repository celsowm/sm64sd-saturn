#include "stage_audio.h"

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_STAGE_MUSIC
#define SM64DS_STAGE_MUSIC 0
#endif
#ifndef SM64DS_STAGE_SFX
#define SM64DS_STAGE_SFX 0
#endif

#if (SM64DS_STAGE_MUSIC || SM64DS_STAGE_SFX) && !SM64DS_VISUAL_DIAGNOSTICS
#include <saturn/audio.h>
#include <saturn/time.h>
#include "stage_data.h"
#if SM64DS_STAGE_MUSIC
#include "stage_music_meta.h"
#endif
#if SM64DS_STAGE_SFX
#include "stage_sfx_meta.h"
#endif

#if SM64DS_STAGE_MUSIC
#ifndef SM64DS_MUSIC_KEY_MACRO
#define SM64DS_MUSIC_KEY_MACRO STAGE_MUSIC_KEY_GROUNDS
#endif
#endif

/* Sequencer buffers live in Low WRAM like other stage state, except on
 * chunk-heavy stages whose Low WRAM is already full (STAGE_CHUNK_CAP > 96
 * keeps its state in High WRAM by the same rule in engine/stage.c). */
#if defined(STAGE_CHUNK_CAP) && STAGE_CHUNK_CAP <= 96u
#define STAGE_AUDIO_STATE __attribute__((section(".wram_l"), aligned(4)))
#else
#define STAGE_AUDIO_STATE
#endif

#define MUSIC_MAX_SAMPLES 32u
#define MUSIC_MAX_EVENTS 3072u
#define MUSIC_ACTIVE_CAP 24u
#define MUSIC_SCRATCH_BYTES 32768u
#define MUSIC_TICKS_PER_MS_NUM 600u /* score ticks are 1/600 s */

typedef struct {
    uint32_t tick;
    uint16_t sample;
    uint16_t gate;
    uint16_t volume;
    int16_t pan;
    uint32_t pitch;
} stage_music_event_t;
_Static_assert(sizeof(stage_music_event_t) == 16u, "score record must match MUSIC.BIN");

typedef struct {
    sat_voice_t voice;
    uint32_t stop_tick;
    uint8_t used;
} music_active_note_t;

typedef struct {
    sat_cd_block_t *cd_block;
    sat_cd_device_t *cd_device;
    sat_cdfs_volume_t *volume;
    sat_sound_t sounds[MUSIC_MAX_SAMPLES];
    sat_sound_t sfx_sounds[MUSIC_MAX_SAMPLES];
    stage_music_event_t score[MUSIC_MAX_EVENTS];
    uint8_t scratch[MUSIC_SCRATCH_BYTES];
    music_active_note_t active[MUSIC_ACTIVE_CAP];
    uint32_t index;
    uint32_t sample_count;
    uint32_t length_ticks;
    uint32_t last_pos;
    uint32_t duck_until_pos;
    uint32_t last_coin_tick;
    uint32_t last_stroke_tick;
    uint32_t start_ms;
    uint32_t shift_ms;       /* time spent paused or suspended */
    uint32_t pause_start_ms;
    uint32_t suspend_start_ms;
    uint8_t sound_valid[MUSIC_MAX_SAMPLES];
    uint8_t sfx_valid[MUSIC_MAX_SAMPLES];
    uint8_t coin_combo;
    uint8_t prev_selection;
    uint8_t tried, ready, sfx_ready, audio_ready, mounted, suspended, was_paused;
} stage_audio_state_t;

static stage_audio_state_t state STAGE_AUDIO_STATE;

volatile struct {
    uint32_t magic, ready, load_step, samples_created, create_errors;
    uint32_t notes_played, notes_stopped, play_errors, no_slot;
    uint32_t loops_completed, active_max, score_events;
    uint32_t sfx_ready, sfx_created, sfx_errors, sfx_plays;
    uint32_t sfx_counts[16];
} g_stage_audio_diag = {.magic = 0x41554449u}; /* 'AUDI' */

static sat_result_t service_audio(void *context) {
    (void)context;
    return sat_audio_update();
}

static void stop_all_notes(stage_audio_state_t *music) {
    for (uint32_t i = 0; i < MUSIC_ACTIVE_CAP; ++i) {
        if (music->active[i].used) {
            (void)sat_voice_stop(music->active[i].voice);
            music->active[i].used = 0u;
            ++g_stage_audio_diag.notes_stopped;
        }
    }
}

static void play_event(stage_audio_state_t *music,
                       const stage_music_event_t *event, uint32_t now_tick) {
    if (event->sample >= music->sample_count ||
        !music->sound_valid[event->sample]) {
        ++g_stage_audio_diag.play_errors;
        return;
    }
    uint32_t slot = MUSIC_ACTIVE_CAP;
    for (uint32_t i = 0; i < MUSIC_ACTIVE_CAP; ++i) {
        if (!music->active[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == MUSIC_ACTIVE_CAP) {
        ++g_stage_audio_diag.no_slot;
        return;
    }
    uint16_t volume = event->volume;
    if (now_tick < music->duck_until_pos)
        volume = (uint16_t)(((uint32_t)volume * 35u) / 100u);
    const sat_sound_play_params_t params = {
        .volume = volume,
        .pan = event->pan,
        .priority = 10u,
        .flags = 0u,
        .pitch = (sat_fx16_t)event->pitch,
        .start_tick = 0u,
    };
    sat_voice_t voice;
    if (sat_sound_play(music->sounds[event->sample], &params, &voice) != SAT_OK) {
        ++g_stage_audio_diag.play_errors;
        return;
    }
    music->active[slot].voice = voice;
    /* Stop at the event's own gate end, not pos+gate: after a hitch many
     * notes come due at once and must expire on their original schedule. */
    music->active[slot].stop_tick = (uint32_t)event->tick + event->gate;
    music->active[slot].used = 1u;
    ++g_stage_audio_diag.notes_played;
}

static void sfx_play_id(stage_audio_state_t *audio, uint32_t id,
                        uint16_t volume, int16_t pan, uint32_t pitch,
                        uint16_t priority) {
#if SM64DS_STAGE_SFX
    if (!audio->sfx_ready || id >= STAGE_SFX_COUNT)
        return;
    const uint32_t bank = stage_sfx_bank_index[id];
    if (bank >= STAGE_SFX_BANK_COUNT || !audio->sfx_valid[bank]) {
        ++g_stage_audio_diag.sfx_errors;
        return;
    }
    const sat_sound_play_params_t params = {
        .volume = volume > SAT_AUDIO_VOLUME_MAX ? SAT_AUDIO_VOLUME_MAX : volume,
        .pan = pan,
        .priority = priority,
        .flags = 0u,
        .pitch = (sat_fx16_t)pitch,
        .start_tick = 0u,
    };
    if (sat_sound_play(audio->sfx_sounds[bank], &params, NULL) == SAT_OK) {
        ++g_stage_audio_diag.sfx_plays;
        if (id < 16u)
            ++g_stage_audio_diag.sfx_counts[id];
    } else {
        ++g_stage_audio_diag.sfx_errors;
    }
#else
    (void)audio;
    (void)id;
    (void)volume;
    (void)pan;
    (void)pitch;
    (void)priority;
#endif
}

static sat_result_t read_exact(stage_audio_state_t *music,
                               const sat_cdfs_file_t *file, uint32_t offset,
                               void *destination, uint32_t bytes) {
    uint32_t read = 0;
    if (sat_cdfs_read_at(music->volume, file, offset, destination, bytes,
                         &read) != SAT_OK ||
        read != bytes)
        return SAT_ERR_IO;
    return SAT_OK;
}

void stage_audio_init_lazy(sat_cd_block_t *cd_block,
                           sat_cd_device_t *cd_device,
                           sat_cdfs_volume_t *volume) {
    stage_audio_state_t *music = &state;
    if (music->tried)
        return;
    music->tried = 1u;
    if (!cd_block || !cd_device || !volume)
        return;
    music->cd_block = cd_block;
    music->cd_device = cd_device;
    music->volume = volume;
#if SM64DS_STAGE_MUSIC
    const stage_music_track_t *track =
        &stage_music_tracks[SM64DS_MUSIC_KEY_MACRO];
    if (track->sample_count > MUSIC_MAX_SAMPLES ||
        track->score_bytes > sizeof(music->score) ||
        track->score_bytes % sizeof(stage_music_event_t) != 0u) {
        g_stage_audio_diag.load_step = 1u;
        return;
    }
#endif
    if (sat_audio_init() != SAT_OK) {
        g_stage_audio_diag.load_step = 2u;
        return;
    }
    if (sat_cd_mount_default(cd_block, service_audio, music, cd_device, 0u,
                             volume) != SAT_OK) {
        g_stage_audio_diag.load_step = 3u;
        return;
    }
    music->mounted = 1u;
    music->audio_ready = 1u;
#if SM64DS_STAGE_MUSIC
    {
        sat_cdfs_file_t file;
        if (sat_cdfs_lookup(volume, "MUSIC.BIN", &file) == SAT_OK &&
            file.size >= STAGE_MUSIC_FILE_BYTES) {
            music->sample_count = track->sample_count;
            for (uint32_t i = 0; i < track->sample_count; ++i) {
                const stage_music_sample_t *entry =
                    &stage_music_samples[track->sample_first + i];
                if (entry->samples > MUSIC_SCRATCH_BYTES ||
                    read_exact(music, &file, entry->offset, music->scratch,
                               entry->samples) != SAT_OK) {
                    ++g_stage_audio_diag.create_errors;
                    continue;
                }
                sat_sound_desc_t desc = {0};
                desc.samples = music->scratch;
                desc.sample_count = entry->samples;
                desc.sample_rate = STAGE_MUSIC_SAMPLE_RATE;
                desc.loop_start = entry->loop_start;
                desc.loop_end = entry->loop_end;
                desc.format = SAT_AUDIO_PCM_S8;
                desc.loop = entry->loop;
                if (sat_sound_create(&music->sounds[i], &desc) == SAT_OK) {
                    music->sound_valid[i] = 1u;
                    ++g_stage_audio_diag.samples_created;
                } else {
                    ++g_stage_audio_diag.create_errors;
                }
            }
            if (read_exact(music, &file, track->score_offset, music->score,
                           track->score_bytes) == SAT_OK) {
                g_stage_audio_diag.score_events =
                    track->score_bytes / sizeof(stage_music_event_t);
                music->length_ticks = track->length_ticks;
                music->start_ms = sat_time_ms();
                music->ready = 1u;
                g_stage_audio_diag.ready = 1u;
            } else {
                g_stage_audio_diag.load_step = 5u;
            }
        } else {
            g_stage_audio_diag.load_step = 4u;
        }
    }
#endif
#if SM64DS_STAGE_SFX
    {
        sat_cdfs_file_t file;
        if (STAGE_SFX_BANK_COUNT <= MUSIC_MAX_SAMPLES &&
            sat_cdfs_lookup(volume, "SFX.BIN", &file) == SAT_OK &&
            file.size >= STAGE_SFX_FILE_BYTES) {
            for (uint32_t i = 0; i < STAGE_SFX_BANK_COUNT; ++i) {
                const stage_sfx_sample_t *entry = &stage_sfx_samples[i];
                if (entry->samples > MUSIC_SCRATCH_BYTES ||
                    read_exact(music, &file, entry->offset, music->scratch,
                               entry->samples) != SAT_OK) {
                    ++g_stage_audio_diag.sfx_errors;
                    continue;
                }
                sat_sound_desc_t desc = {0};
                desc.samples = music->scratch;
                desc.sample_count = entry->samples;
                desc.sample_rate = entry->rate;
                desc.format = SAT_AUDIO_PCM_S8;
                desc.loop = 0u;
                if (sat_sound_create(&music->sfx_sounds[i], &desc) == SAT_OK) {
                    music->sfx_valid[i] = 1u;
                    ++g_stage_audio_diag.sfx_created;
                } else {
                    ++g_stage_audio_diag.sfx_errors;
                }
            }
            music->sfx_ready = 1u;
            g_stage_audio_diag.sfx_ready = 1u;
        } else {
            g_stage_audio_diag.load_step = 7u;
        }
    }
#endif
    g_stage_audio_diag.load_step = 6u;
}

void stage_audio_observe(const sm64ds_player_t *before,
                         const sm64ds_player_t *after,
                         const sm64ds_actor_hit_t *hit) {
#if SM64DS_STAGE_SFX
    stage_audio_state_t *music = &state;
    if (!music->sfx_ready || !before || !after)
        return;
    if (!before->dead && after->dead) {
        sfx_play_id(music, STAGE_SFX_DEATH, 230u, 0, SAT_FX16_ONE, 14u);
    } else if (after->health < before->health && !after->dead) {
        sfx_play_id(music, STAGE_SFX_HURT, 220u, 0, SAT_FX16_ONE, 12u);
    }
    if (after->jumps > before->jumps)
        sfx_play_id(music, STAGE_SFX_JUMP, 200u, 0, SAT_FX16_ONE, 6u);
    if (after->landings > before->landings) {
        const uint32_t fall = before->velocity_y < 0
            ? (uint32_t)(-(int64_t)before->velocity_y) : 0u;
        uint32_t volume = 90u + fall / (65536u / 8u);
        if (volume > 210u)
            volume = 210u;
        sfx_play_id(music, STAGE_SFX_LAND, (uint16_t)volume, 0,
                    SAT_FX16_ONE, 5u);
    }
    if (after->coins > before->coins) {
        if (after->ticks - music->last_coin_tick > 45u)
            music->coin_combo = 0u;
        uint32_t pitch = SAT_FX16_ONE +
            (uint32_t)music->coin_combo * (SAT_FX16_ONE / 16u);
        if (pitch > SAT_FX16_ONE * 3u / 2u)
            pitch = SAT_FX16_ONE * 3u / 2u;
        if (music->coin_combo < 8u)
            ++music->coin_combo;
        music->last_coin_tick = after->ticks;
        sfx_play_id(music, STAGE_SFX_COIN, 210u, 0, pitch, 8u);
    }
    if (!before->swimming && after->swimming)
        sfx_play_id(music, STAGE_SFX_SPLASH, 210u, 0, SAT_FX16_ONE, 7u);
    if (after->swimming && before->swim_phase != 2u &&
        after->swim_phase == 2u &&
        after->ticks - music->last_stroke_tick >= 12u) {
        music->last_stroke_tick = after->ticks;
        sfx_play_id(music, STAGE_SFX_STROKE, 120u, 0, SAT_FX16_ONE, 4u);
    }
    if (hit) {
        if (hit->bounce)
            sfx_play_id(music, STAGE_SFX_STOMP, 200u, 0, SAT_FX16_ONE, 9u);
        if (hit->stars || hit->star_index)
            sfx_play_id(music, STAGE_SFX_STAR, 235u, 0, SAT_FX16_ONE, 14u);
        if (hit->boss_defeated) {
            sfx_play_id(music, STAGE_SFX_STAR, 235u, 0,
                        SAT_FX16_ONE * 3u / 2u, 15u);
            music->duck_until_pos = music->last_pos + 1800u; /* ~3 s of score */
        }
    }
#else
    (void)before;
    (void)after;
    (void)hit;
#endif
}

void stage_audio_warp(void) {
#if SM64DS_STAGE_SFX
    sfx_play_id(&state, STAGE_SFX_WARP, 220u, 0, SAT_FX16_ONE, 9u);
#endif
}

void stage_audio_update(uint8_t paused, uint8_t pause_selection) {
    stage_audio_state_t *music = &state;
    if (!music->audio_ready)
        return;
    (void)sat_audio_update();
    if (music->suspended)
        return;
    const uint32_t now_ms = sat_time_ms();
    if (paused && !music->was_paused) {
        if (music->ready)
            stop_all_notes(music);
        music->pause_start_ms = now_ms;
        music->was_paused = 1u;
#if SM64DS_STAGE_SFX
        sfx_play_id(music, STAGE_SFX_PAUSE_OPEN, 200u, 0, SAT_FX16_ONE, 10u);
#endif
    } else if (!paused && music->was_paused) {
        music->shift_ms += now_ms - music->pause_start_ms;
        music->was_paused = 0u;
#if SM64DS_STAGE_SFX
        sfx_play_id(music, STAGE_SFX_PAUSE_CLOSE, 180u, 0, SAT_FX16_ONE, 10u);
#endif
    }
    if (paused) {
#if SM64DS_STAGE_SFX
        if (pause_selection != music->prev_selection)
            sfx_play_id(music, STAGE_SFX_PAUSE_CURSOR, 160u, 0,
                        SAT_FX16_ONE, 10u);
#endif
        music->prev_selection = pause_selection;
        return;
    }
    music->prev_selection = pause_selection;
    if (!music->ready)
        return;
    const uint32_t length = music->length_ticks;
    if (!length)
        return;
    const uint32_t elapsed_ticks =
        (uint32_t)(((uint64_t)(now_ms - music->start_ms - music->shift_ms) *
                    MUSIC_TICKS_PER_MS_NUM) /
                   1000u);
    const uint32_t pos = elapsed_ticks % length;
    if (pos < music->last_pos) {
        stop_all_notes(music);
        music->index = 0;
        ++g_stage_audio_diag.loops_completed;
    }
    music->last_pos = pos;
    const uint32_t event_count = g_stage_audio_diag.score_events;
    while (music->index < event_count &&
           music->score[music->index].tick <= pos) {
        const stage_music_event_t *event = &music->score[music->index];
        if ((uint32_t)event->tick + event->gate > pos)
            play_event(music, event, pos);
        ++music->index;
    }
    uint32_t active_count = 0;
    for (uint32_t i = 0; i < MUSIC_ACTIVE_CAP; ++i) {
        if (!music->active[i].used)
            continue;
        if (music->active[i].stop_tick <= pos) {
            (void)sat_voice_stop(music->active[i].voice);
            music->active[i].used = 0u;
            ++g_stage_audio_diag.notes_stopped;
        } else {
            ++active_count;
        }
    }
    if (active_count > g_stage_audio_diag.active_max)
        g_stage_audio_diag.active_max = active_count;
}

void stage_audio_suspend(void) {
    stage_audio_state_t *music = &state;
    if (!music->audio_ready || music->suspended)
        return;
    if (music->ready)
        stop_all_notes(music);
    music->suspend_start_ms = sat_time_ms();
    music->suspended = 1u;
    if (music->mounted) {
        (void)sat_cdfs_unmount(music->volume);
        music->mounted = 0u;
    }
}

void stage_audio_resume(void) {
    stage_audio_state_t *music = &state;
    if (!music->suspended)
        return;
    music->shift_ms += sat_time_ms() - music->suspend_start_ms;
    music->suspended = 0u;
    if (sat_cd_mount_default(music->cd_block, service_audio, music,
                             music->cd_device, 0u, music->volume) == SAT_OK) {
        music->mounted = 1u;
    } else {
        music->ready = 0u;
        music->sfx_ready = 0u;
        g_stage_audio_diag.ready = 0u;
        g_stage_audio_diag.sfx_ready = 0u;
    }
}

#else /* neither music nor SFX enabled, or diagnostics: silent stubs */

void stage_audio_init_lazy(sat_cd_block_t *cd_block,
                           sat_cd_device_t *cd_device,
                           sat_cdfs_volume_t *volume) {
    (void)cd_block;
    (void)cd_device;
    (void)volume;
}

void stage_audio_update(uint8_t paused, uint8_t pause_selection) {
    (void)paused;
    (void)pause_selection;
}

void stage_audio_observe(const sm64ds_player_t *before,
                         const sm64ds_player_t *after,
                         const sm64ds_actor_hit_t *hit) {
    (void)before;
    (void)after;
    (void)hit;
}

void stage_audio_warp(void) {
}

void stage_audio_suspend(void) {
}

void stage_audio_resume(void) {
}

#endif
