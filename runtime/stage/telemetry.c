#include "telemetry.h"

#include "../actors/actor.h"

volatile stage_telemetry_t g_sm64ds_castle_stats={.magic=0x43415331};

void stage_telemetry_set_texture_budget(uint32_t initial,uint32_t estimate) {
    g_sm64ds_castle_stats.texture_arena_initial=initial;
    g_sm64ds_castle_stats.texture_estimate=estimate;
}

void stage_telemetry_set_texture_remaining(uint32_t remaining) {
    g_sm64ds_castle_stats.texture_arena_remaining=remaining;
}

void stage_telemetry_set_camera(int32_t requested_yaw,int32_t actual_yaw,
                                int32_t clearance) {
    g_sm64ds_castle_stats.requested_yaw=requested_yaw;
    g_sm64ds_castle_stats.actual_camera_yaw=actual_yaw;
    g_sm64ds_castle_stats.camera_clearance=clearance;
}

void stage_telemetry_set_clip_candidates(stage_telemetry_clip_counter_t counter,
                                         uint32_t count) {
    switch(counter) {
        case STAGE_TELEMETRY_SKY_CLIP_CANDIDATES:
            g_sm64ds_castle_stats.sky_clip_candidates=count;break;
        case STAGE_TELEMETRY_CASTLE_CLIP_CANDIDATES:
            g_sm64ds_castle_stats.castle_clip_candidates=count;break;
        case STAGE_TELEMETRY_BODY_CLIP_CANDIDATES:
            g_sm64ds_castle_stats.body_clip_candidates=count;break;
        case STAGE_TELEMETRY_HEAD_CLIP_CANDIDATES:
            g_sm64ds_castle_stats.head_clip_candidates=count;break;
    }
}

void stage_telemetry_set_water_plane_faces(uint32_t count) {
    g_sm64ds_castle_stats.water_plane_faces=count;
}

void stage_telemetry_capture_frame(const stage_telemetry_frame_t *frame) {
    if(!frame || !frame->player || !frame->view || !frame->scene || !frame->stage)
        return;
    const sm64ds_player_t *player=frame->player;
    const sat_camera3d_t *camera=frame->view;
    const sat_scene_stats_t *scene=frame->scene;
    ++g_sm64ds_castle_stats.frames;
    g_sm64ds_castle_stats.ticks=player->ticks;
    g_sm64ds_castle_stats.jumps=player->jumps;
    g_sm64ds_castle_stats.landings=player->landings;
    g_sm64ds_castle_stats.wall_hits=player->wall_hits;
    g_sm64ds_castle_stats.resets=player->resets;
    g_sm64ds_castle_stats.x=player->feet.x;
    g_sm64ds_castle_stats.y=player->feet.y;
    g_sm64ds_castle_stats.z=player->feet.z;
    g_sm64ds_castle_stats.velocity_y=player->velocity_y;
    g_sm64ds_castle_stats.grounded=player->grounded;
    g_sm64ds_castle_stats.climbing=player->climbing;
    g_sm64ds_castle_stats.climb_count=player->climb_count;
    g_sm64ds_castle_stats.camera_x=camera->eye.x;
    g_sm64ds_castle_stats.camera_y=camera->eye.y;
    g_sm64ds_castle_stats.camera_z=camera->eye.z;
    g_sm64ds_castle_stats.target_x=camera->target.x;
    g_sm64ds_castle_stats.target_y=camera->target.y;
    g_sm64ds_castle_stats.target_z=camera->target.z;
    g_sm64ds_castle_stats.mario_facing=frame->facing*SAT_FX16_ONE;
    g_sm64ds_castle_stats.camera_fov_y=camera->fov_y;
    g_sm64ds_castle_stats.health=player->health;
    g_sm64ds_castle_stats.max_health=player->max_health;
    g_sm64ds_castle_stats.dead=player->dead;
    g_sm64ds_castle_stats.coins=player->coins;
    g_sm64ds_castle_stats.star_bits=frame->star_bits;
    for(uint32_t k=0;k<frame->stage->actor_count;++k) {
        const sm64ds_actor_kind_t *boss=frame->stage->actors[k];
        if(boss->behavior!=SM64DS_ACTOR_BOSS) continue;
        g_sm64ds_castle_stats.boss_hp=boss->hp_left;
        g_sm64ds_castle_stats.boss_held=sm64ds_actor_held(boss);
        for(uint16_t i=0;i<boss->count;++i) {
            g_sm64ds_castle_stats.boss_state=boss->st[i];
            g_sm64ds_castle_stats.boss_x=boss->pos[i].x;
            g_sm64ds_castle_stats.boss_y=boss->pos[i].y;
            g_sm64ds_castle_stats.boss_z=boss->pos[i].z;
        }
    }
    g_sm64ds_castle_stats.clip=frame->clip;
    g_sm64ds_castle_stats.commands=scene->commands_used;
    g_sm64ds_castle_stats.skipped=scene->skipped_faces;
    g_sm64ds_castle_stats.faces=scene->submitted_faces;
    g_sm64ds_castle_stats.paused=(uint32_t)frame->paused;
    g_sm64ds_castle_stats.culled=scene->culled_faces;
    g_sm64ds_castle_stats.clipped=scene->clipped_faces;
    g_sm64ds_castle_stats.fallback=scene->fallback_faces;
}

int32_t stage_telemetry_camera_clearance(void) {
    return g_sm64ds_castle_stats.camera_clearance;
}

uint32_t stage_telemetry_texture_remaining(void) {
    return g_sm64ds_castle_stats.texture_arena_remaining;
}
