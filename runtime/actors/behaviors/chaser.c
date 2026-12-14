#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE
#define ACTIVE_RANGE (120 * ONE)
#define RESPAWN_STEPS 300u
#define ACTOR_UPDATE_RANGE (200 * ONE)

void sm64ds_actor_behavior_update_chaser(sm64ds_actor_kind_t* k,
        const sm64ds_collision_t* col,const sm64ds_player_t* pl,
        sm64ds_actor_hit_t* hit) {
    if (k->behavior != SM64DS_ACTOR_CHASER) return;
    const sat_vec3_t* feet = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) {
            if (--k->tm[i] == 0) {
                k->pos[i] = k->positions[i];
                k->yaw_live[i] = k->yaw_deg[i];
                k->st[i] = SM64DS_ACTOR_IDLE;
                (void)sm64ds_actor_world_scaled(k, i, ONE);
            }
            continue;
        }
        if (sm64ds_actor_out_of_range(&k->pos[i], feet, ACTOR_UPDATE_RANGE)) {
            k->st[i] = SM64DS_ACTOR_IDLE;
            continue;
        }
        const int32_t dx = feet->x - k->pos[i].x, dz = feet->z - k->pos[i].z;
        const int32_t dy = feet->y - k->pos[i].y;
        const int near_y = dy < 12 * ONE && dy > -12 * ONE;
        if (k->st[i] == SM64DS_ACTOR_FUSE) {
            if (--k->tm[i] == 0) {
                const int32_t ex = dx >> 8, ez = dz >> 8;
                const int32_t d = (int32_t)sat_isqrt32((uint32_t)(ex * ex + ez * ez)) << 8;
                if (d < k->blast && near_y && !pl->invuln)
                    sm64ds_actor_push_away(hit, dx, dz, d);
                k->st[i] = SM64DS_ACTOR_DEAD;
                k->tm[i] = RESPAWN_STEPS;
            }
            continue;
        }
        if (dx > ACTIVE_RANGE || dx < -ACTIVE_RANGE ||
            dz > ACTIVE_RANGE || dz < -ACTIVE_RANGE) continue;
        const int32_t ax = dx >> 8, az = dz >> 8;
        const int32_t dist = (int32_t)sat_isqrt32((uint32_t)(ax * ax + az * az)) << 8;
        if (dist < k->radius && near_y) {
            /* Goomba (no fuse, decomp KURIBO): a stomp from above kills it and
             * bounces Mario (JumpedOnByPlayer); a side touch hurts Mario and
             * the Goomba stays alive, hopping on (ActAttackedMario). */
            if (!k->fuse_steps && dy > 0 && pl->velocity_y < 0) {
                hit->bounce = 1;
                k->st[i] = SM64DS_ACTOR_DEAD;
                k->tm[i] = RESPAWN_STEPS;
                continue;
            }
            if (!pl->invuln) {
                if (k->fuse_steps) {
                    k->st[i] = SM64DS_ACTOR_FUSE;
                    k->tm[i] = k->fuse_steps;
                } else {
                    sm64ds_actor_push_away(hit, dx, dz, dist);
                }
            }
            continue;
        }
        if (dist >= k->range || dist == 0) { k->st[i] = SM64DS_ACTOR_IDLE; continue; }
        k->st[i] = SM64DS_ACTOR_CHASING;
        const int32_t nx = k->pos[i].x + (int32_t)(((int64_t)dx * k->speed) / dist);
        const int32_t nz = k->pos[i].z + (int32_t)(((int64_t)dz * k->speed) / dist);
        int32_t h;
        if (sm64ds_floor(col, nx, nz, k->pos[i].y + 8 * ONE, &h) &&
            h - k->pos[i].y < 6 * ONE && k->pos[i].y - h < 24 * ONE) {
            k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = h;
        }
        k->yaw_live[i] = (int16_t)(((int32_t)sat_atan2_16(dx, dz) * 360) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
