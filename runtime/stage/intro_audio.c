#include "intro_audio.h"

#include <saturn/audio.h>
#include <saturn/asset.h>
#include <saturn/disc_stream.h>
#include <saturn/music.h>
#include <saturn/music_codecs.h>
#include "castle_intro_sfx.h"
#include "intro_audio_meta.h"

SAT_MUSIC_CODECS_ADX_FROM_DISC_ONLY;

typedef struct {
    sat_cd_block_t *cd_block;
    sat_cd_device_t *cd_device;
    sat_cdfs_volume_t *volume;
    sat_disc_stream_t disc;
    sat_cdfs_file_source_t source;
    sat_cdfs_source_desc_t source_desc;
    sat_asset_desc_t asset_desc;
    sat_asset_t asset;
    sat_music_t music;
    sat_sound_t whoosh;
    sat_sound_t pipe;
    uint8_t ready,mounted,music_open;
    uint8_t workspace[SAT_MUSIC_DISC_WORKSPACE_BYTES(16384u,1u)];
} stage_intro_audio_t;

static stage_intro_audio_t state __attribute__((section(".wram_l"),aligned(4)));

static sat_result_t service_audio(void *ctx) {
    const stage_intro_audio_t *audio=(const stage_intro_audio_t *)ctx;
    return audio && audio->ready ? sat_audio_update() : SAT_OK;
}

void stage_intro_audio_init(sat_cd_block_t *cd_block,
                            sat_cd_device_t *cd_device,
                            sat_cdfs_volume_t *volume) {
    stage_intro_audio_t *audio=&state;
    if (!cd_block || !cd_device || !volume) return;
    audio->cd_block=cd_block;
    audio->cd_device=cd_device;
    audio->volume=volume;
    if (sat_audio_init()!=SAT_OK) return;
    audio->ready=1u;

    sat_sound_desc_t desc={0};
    desc.samples=castle_intro_whoosh_pcm;
    desc.sample_count=CASTLE_INTRO_WHOOSH_SAMPLES;
    desc.sample_rate=CASTLE_INTRO_SFX_RATE;
    desc.format=SAT_AUDIO_PCM_S8;
    (void)sat_sound_create(&audio->whoosh,&desc);
    desc.samples=castle_intro_pipe_pcm;
    desc.sample_count=CASTLE_INTRO_PIPE_SAMPLES;
    (void)sat_sound_create(&audio->pipe,&desc);

    if (sat_cd_mount_default(cd_block,service_audio,audio,cd_device,0u,volume)!=SAT_OK) return;
    audio->mounted=1u;
    if (sat_disc_stream_init(&audio->disc,cd_block)!=SAT_OK) return;
    audio->source_desc=(sat_cdfs_source_desc_t){
        SM64DS_AUDIO_OPENING_DISC_PATH,"disc/" SM64DS_AUDIO_OPENING_DISC_PATH,
        SM64DS_AUDIO_OPENING_BYTES
    };
    if (sat_cdfs_register_source_manifest(volume,&audio->source_desc,1u,&audio->source)!=SAT_OK) return;
    audio->asset_desc=(sat_asset_desc_t){0};
    audio->asset_desc.logical_path="music/opening";
    audio->asset_desc.source_path="disc/" SM64DS_AUDIO_OPENING_DISC_PATH;
    audio->asset_desc.size=audio->source.file.size;
    audio->asset_desc.sample_rate=SM64DS_AUDIO_OPENING_SAMPLE_RATE;
    audio->asset_desc.sample_count=SM64DS_AUDIO_OPENING_SAMPLE_COUNT;
    audio->asset_desc.channels=SM64DS_AUDIO_OPENING_CHANNELS;
    audio->asset_desc.format=SM64DS_AUDIO_OPENING_FORMAT;
    audio->asset_desc.kind=SAT_ASSET_STREAM;
    if (sat_asset_register_manifest(&audio->asset_desc,1u,&audio->asset)!=SAT_OK) return;
    const sat_music_desc_t music_desc={
        .asset="music/opening",.disc=&audio->disc,.workspace=audio->workspace,
        .workspace_bytes=sizeof(audio->workspace),.ring_frames=16384u
    };
    if (sat_music_open(&audio->music,&music_desc)==SAT_OK) {
        if (sat_music_play(audio->music)==SAT_OK) audio->music_open=1u;
        else (void)sat_music_close(audio->music);
    }
}

void stage_intro_audio_update(void) {
    stage_intro_audio_t *audio=&state;
    if (audio->music_open) (void)sat_music_update(audio->music);
    if (audio->ready) (void)sat_audio_update();
}

void stage_intro_audio_play(stage_intro_sfx_t sound,uint16_t volume) {
    stage_intro_audio_t *audio=&state;
    if (!audio->ready) return;
    sat_sound_t clip=sound==STAGE_INTRO_SFX_WHOOSH?audio->whoosh:audio->pipe;
    const sat_sound_play_params_t params={
        .volume=volume,.pan=0,.priority=12u,.flags=0u,.pitch=SAT_FX16_ONE,.start_tick=0u
    };
    (void)sat_sound_play(clip,&params,0);
}

void stage_intro_audio_finish(void) {
    stage_intro_audio_t *audio=&state;
    if (audio->music_open) {
        (void)sat_music_stop(audio->music);
        (void)sat_music_close(audio->music);
        audio->music_open=0u;
    }
    if (audio->ready) {
        (void)sat_audio_shutdown();
        audio->ready=0u;
    }
    if (audio->mounted) {
        (void)sat_cdfs_unmount(audio->volume);
        audio->mounted=0u;
    }
}
