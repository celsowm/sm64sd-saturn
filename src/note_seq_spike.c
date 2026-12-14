/* Native note-sequencer spike: plays one converted DS sequence (see
 * tools/convert_note_seq.py) through resident SCSP samples. The SH-2 walks
 * the score once per frame; sat_sound_play keys each note and sat_voice_stop
 * ends it at its gate tick. The score is the sequence's loop section, so it
 * restarts seamlessly. Diagnostics are dumped by the harness probe. */
#include <saturn/app.h>
#include <saturn/audio.h>
#include <saturn/time.h>
#include "note_seq_data.h"

#define ACTIVE_CAP 32u
#define TICKS_PER_MS_X1000 600u /* score ticks are 1/600 s */

typedef struct {
    sat_voice_t voice;
    uint32_t stop_tick;
    uint8_t used;
} active_note_t;

volatile struct {
    uint32_t magic;
    uint32_t sounds_created;
    uint32_t create_errors;
    uint32_t notes_played;
    uint32_t notes_stopped;
    uint32_t play_errors;
    uint32_t no_slot;
    uint32_t loops_completed;
    uint32_t active_max;
    uint32_t frames;
} g_note_seq_spike = {.magic = 0x4E534551u}; /* 'NSEQ' */

static sat_sound_t sounds[64];
static active_note_t active[ACTIVE_CAP];

static void stop_all_notes(void) {
    for (uint32_t i = 0; i < ACTIVE_CAP; ++i) {
        if (active[i].used) {
            (void)sat_voice_stop(active[i].voice);
            active[i].used = 0u;
            ++g_note_seq_spike.notes_stopped;
        }
    }
}

static void play_note(const note_seq_event_t *event, uint32_t now_tick) {
    uint32_t slot = ACTIVE_CAP;
    for (uint32_t i = 0; i < ACTIVE_CAP; ++i) {
        if (!active[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == ACTIVE_CAP) {
        ++g_note_seq_spike.no_slot;
        return;
    }
    const sat_sound_play_params_t params = {
        .volume = event->volume,
        .pan = event->pan,
        .priority = 10u,
        .flags = 0u,
        .pitch = (sat_fx16_t)event->pitch,
        .start_tick = 0u,
    };
    sat_voice_t voice;
    if (sat_sound_play(sounds[event->sample], &params, &voice) != SAT_OK) {
        ++g_note_seq_spike.play_errors;
        return;
    }
    active[slot].voice = voice;
    active[slot].stop_tick = now_tick + event->gate;
    active[slot].used = 1u;
    ++g_note_seq_spike.notes_played;
    uint32_t active_count = 0;
    for (uint32_t i = 0; i < ACTIVE_CAP; ++i)
        if (active[i].used) ++active_count;
    if (active_count > g_note_seq_spike.active_max)
        g_note_seq_spike.active_max = active_count;
}

int main(void) {
    const sat_video_config_t video = {320, 224, SAT_VIDEO_AUTO, 0};
    SAT_PANIC_IF_ERROR(sat_init(&video));
    SAT_PANIC_IF_ERROR(sat_vdp1_set_frame_mode(SAT_VDP1_FRAME_ON_SUBMIT));
    SAT_PANIC_IF_ERROR(sat_audio_init());
    if (note_seq_sample_count > sizeof(sounds) / sizeof(sounds[0]))
        SAT_PANIC_IF_ERROR(SAT_ERR_CAPACITY);
    for (uint32_t i = 0; i < note_seq_sample_count; ++i) {
        const note_seq_sample_t *sample = &note_seq_samples[i];
        sat_sound_desc_t desc = {0};
        desc.samples = sample->samples;
        desc.sample_count = sample->sample_count;
        desc.sample_rate = sample->sample_rate;
        desc.loop_start = sample->loop_start;
        desc.loop_end = sample->loop_end;
        desc.format = SAT_AUDIO_PCM_S8;
        desc.loop = sample->loop;
        if (sat_sound_create(&sounds[i], &desc) == SAT_OK)
            ++g_note_seq_spike.sounds_created;
        else
            ++g_note_seq_spike.create_errors;
    }

    const uint32_t length = note_seq_length_ticks;
    const uint32_t start_ms = sat_time_ms();
    uint32_t index = 0;
    uint32_t last_pos = 0;
    for (;;) {
        SAT_PANIC_IF_ERROR(sat_wait_vblank());
        (void)sat_audio_update();
        const uint32_t elapsed_ticks =
            (uint32_t)(((uint64_t)(sat_time_ms() - start_ms) *
                        TICKS_PER_MS_X1000) /
                       1000u);
        const uint32_t pos = length ? elapsed_ticks % length : 0u;
        if (pos < last_pos) { /* wrapped: restart the loop cleanly */
            stop_all_notes();
            index = 0;
            ++g_note_seq_spike.loops_completed;
        }
        last_pos = pos;
        while (index < note_seq_event_count &&
               note_seq_events[index].tick <= pos) {
            play_note(&note_seq_events[index], pos);
            ++index;
        }
        for (uint32_t i = 0; i < ACTIVE_CAP; ++i) {
            if (active[i].used && active[i].stop_tick <= pos) {
                (void)sat_voice_stop(active[i].voice);
                active[i].used = 0u;
                ++g_note_seq_spike.notes_stopped;
            }
        }
        ++g_note_seq_spike.frames;
        SAT_PANIC_IF_ERROR(sat_begin_frame());
        SAT_PANIC_IF_ERROR(sat_end_frame());
    }
}
