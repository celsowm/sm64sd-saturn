#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE
#define ACTIVE_RANGE (120 * ONE)

static sat_vec3_t s_boss_death_pos __attribute__((section(".wram_l"),aligned(4)));
static uint8_t s_boss_death_valid __attribute__((section(".wram_l"),aligned(4)));

void sm64ds_actor_boss_record_death(const sat_vec3_t *position) {
    s_boss_death_pos=*position;
    s_boss_death_valid=1u;
}

uint8_t sm64ds_actor_boss_death_position(sat_vec3_t *position) {
    if (!s_boss_death_valid || !position) return 0u;
    *position=s_boss_death_pos;
    return 1u;
}

void sm64ds_actor_behavior_update_boss(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                        const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    if (k->defeated) return;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        if (k->st[i] == SM64DS_ACTOR_STUNNED) {
            /* Stunned: a stomp on the stunned boss still counts. */
            if (--k->tm[i] == 0) k->st[i] = SM64DS_ACTOR_IDLE;
            const sat_vec3_t* feet = &pl->feet;
            const int32_t dx = feet->x - k->pos[i].x, dz = feet->z - k->pos[i].z;
            const int32_t dy = feet->y - k->pos[i].y;
            const int32_t ax = dx >> 8, az = dz >> 8;
            const int32_t dist = (int32_t)sat_isqrt32((uint32_t)(ax * ax + az * az)) << 8;
            if (dist < k->radius && dy > k->top && pl->velocity_y < 0) {
                hit->bounce = 1;
                if (--k->hp_left == 0) {
                    k->defeated = 1;
                    k->st[i] = SM64DS_ACTOR_DEAD;
                    hit->boss_defeated = 1;
                    sm64ds_actor_boss_record_death(&k->pos[i]);
                    if (k->unlock) *(uint8_t*)k->unlock = 1;
                } else {
                    k->st[i] = SM64DS_ACTOR_STUNNED;
                    k->tm[i] = k->stun_steps ? k->stun_steps : 90;
                }
            }
            continue;
        }
        if (k->st[i] == SM64DS_ACTOR_FLYING) {   /* thrown: ballistics */
            k->pos[i].x += k->vx[i];
            k->pos[i].z += k->vz[i];
            k->vy[i] -= ONE / 8;
            k->pos[i].y += k->vy[i];
            int32_t h;
            if (k->vy[i] <= 0 && sm64ds_floor(col, k->pos[i].x, k->pos[i].z,
                                              k->pos[i].y + ONE / 4, &h) &&
                k->pos[i].y <= h + ONE / 8) {
                k->pos[i].y = h; k->vy[i] = 0; k->vx[i] = 0; k->vz[i] = 0;
                k->st[i] = SM64DS_ACTOR_STUNNED;
                k->tm[i] = k->stun_steps ? k->stun_steps : 90;
                /* A thrown boss hurts other actors nearby (chain reaction). */
                if (k->hp_left > 0 && k->radius > 0) hit->bounce = hit->bounce;
            }
            k->yaw_live[i] = (int16_t)((k->yaw_live[i] + 10) % 360);
            (void)sm64ds_actor_world_scaled(k, i, ONE);
            continue;
        }
        if (k->st[i] == SM64DS_ACTOR_HELD) {     /* carried: follow Mario */
            const sat_vec3_t* feet = &pl->feet;
            const int32_t h = feet->y + 20 * ONE;
            k->pos[i].x = feet->x;
            k->pos[i].z = feet->z;
            k->pos[i].y = h;
            k->yaw_live[i] = pl->held_yaw;
            (void)sm64ds_actor_world_scaled(k, i, ONE);
            continue;
        }
        const sat_vec3_t* feet = &pl->feet;
        const int32_t dx = feet->x - k->pos[i].x, dz = feet->z - k->pos[i].z;
        const int32_t dy = feet->y - k->pos[i].y;
        if (dx > ACTIVE_RANGE || dx < -ACTIVE_RANGE || dz > ACTIVE_RANGE || dz < -ACTIVE_RANGE) continue;
        const int32_t ax = dx >> 8, az = dz >> 8;
        const int32_t dist = (int32_t)sat_isqrt32((uint32_t)(ax * ax + az * az)) << 8;
        if (dist < k->radius && dy > -8 * ONE && dy < k->top + 12 * ONE) {
            if (dy > k->top && pl->velocity_y < 0) {          /* stomped from above */
                hit->bounce = 1;
                if (--k->hp_left == 0) {
                    k->defeated = 1;
                    k->st[i] = SM64DS_ACTOR_DEAD;
                    hit->boss_defeated = 1;
                    sm64ds_actor_boss_record_death(&k->pos[i]);
                    if (k->unlock) *(uint8_t*)k->unlock = 1;
                } else {
                    k->st[i] = SM64DS_ACTOR_STUNNED;
                    k->tm[i] = k->stun_steps ? k->stun_steps : 90;
                }
            } else if (!pl->invuln) {                        /* bumped from the side */
                sm64ds_actor_push_away(hit, dx, dz, dist);
            }
            continue;
        }
        if (dist >= k->range || dist == 0) { k->st[i] = SM64DS_ACTOR_IDLE; continue; }
        k->st[i] = SM64DS_ACTOR_CHASING;
        const int32_t nx = k->pos[i].x + (int32_t)(((int64_t)dx * k->speed) / dist);
        const int32_t nz = k->pos[i].z + (int32_t)(((int64_t)dz * k->speed) / dist);
        int32_t h;
        /* King Bob-omb rolls down the hill after Mario, so he may drop far in
         * one step (unlike the small chasers). Clamp only absurd teleports. */
        if (sm64ds_floor(col, nx, nz, k->pos[i].y + 8 * ONE, &h) &&
            h - k->pos[i].y < 6 * ONE && k->pos[i].y - h < 96 * ONE) {
            k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = h;
        }
        k->yaw_live[i] = (int16_t)(((int32_t)sat_atan2_16(dx, dz) * 360) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

/* Grab/hold/throw the boss: `grab` edge-triggered picks up a stunned or idle
 * boss in front of Mario; `throw` releases it with an arc and counts one hit
 * (three throws beat the three-star boss). */
void sm64ds_actor_grab(sm64ds_actor_kind_t* k, const sm64ds_player_t* pl, uint8_t grab, uint8_t throw, sm64ds_actor_hit_t* hit) {
    if (k->grab) { k->grab(k, pl, grab, throw); return; }
    if (k->behavior != SM64DS_ACTOR_BOSS || k->defeated) return;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        const sat_vec3_t* feet = &pl->feet;
        const int32_t dx = k->pos[i].x - feet->x, dz = k->pos[i].z - feet->z;
        const int32_t ax = dx >> 8, az = dz >> 8;
        const int32_t dist = (int32_t)sat_isqrt32((uint32_t)(ax * ax + az * az)) << 8;
        if (k->st[i] == SM64DS_ACTOR_HELD) {
            if (throw) {
                /* Launch along Mario's facing, with an upward arc. */
                const int32_t s = sat_sin_deg(pl->held_yaw * ONE);
                const int32_t c = sat_cos_deg(pl->held_yaw * ONE);
                k->vx[i] = sat_fx16_mul(s, 6 * ONE);
                k->vz[i] = sat_fx16_mul(c, 6 * ONE);
                k->vy[i] = 5 * ONE;
                k->pos[i].x = feet->x + sat_fx16_mul(s, 12 * ONE);
                k->pos[i].z = feet->z + sat_fx16_mul(c, 12 * ONE);
                k->pos[i].y = feet->y + 16 * ONE;
                k->st[i] = SM64DS_ACTOR_FLYING;
                if (--k->hp_left == 0) {
                    k->defeated = 1;
                    k->st[i] = SM64DS_ACTOR_DEAD;
                    hit->boss_defeated = 1;
                    sm64ds_actor_boss_record_death(&k->pos[i]);
                    /* The star kind waits on this byte (`.unlock`). */
                    if (k->unlock) *(uint8_t*)k->unlock = 1;
                }
                (void)sm64ds_actor_world_scaled(k, i, ONE);
                return;
            }
            continue;
        }
        if (grab && (k->st[i] == SM64DS_ACTOR_STUNNED || k->st[i] == SM64DS_ACTOR_IDLE) &&
            dist < k->radius + 8 * ONE && pl->feet.y + 8 * ONE > k->pos[i].y &&
            pl->feet.y - 8 * ONE < k->pos[i].y + k->top) {
            k->st[i] = SM64DS_ACTOR_HELD;
            k->vy[i] = k->vx[i] = k->vz[i] = 0;
            return;
        }
    }
}

uint8_t sm64ds_actor_held(const sm64ds_actor_kind_t* k) {
    if (k->behavior != SM64DS_ACTOR_BOSS) return 0;
    for (uint32_t i = 0; i < k->count; ++i)
        if (k->st[i] == SM64DS_ACTOR_HELD) return 1;
    return 0;
}
