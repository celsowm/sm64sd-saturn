#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE

void sm64ds_actor_behavior_update_wanwan(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                          const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        const int32_t dx = pl->feet.x - k->pos[i].x, dz = pl->feet.z - k->pos[i].z;
        const int32_t dy = pl->feet.y - k->pos[i].y;
        const int32_t ax = dx >> 8, az = dz >> 8;
        const int32_t dist = (int32_t)sat_isqrt32((uint32_t)(ax * ax + az * az)) << 8;
        if (dist < k->radius && dy < 24 * ONE && dy > -16 * ONE) {
            if (!pl->invuln) sm64ds_actor_push_away(hit, dx, dz, dist);
            continue;
        }
        if (dist >= k->range || dist == 0) { k->st[i] = SM64DS_ACTOR_IDLE; continue; }
        k->st[i] = SM64DS_ACTOR_CHASING;
        /* Chain Chomp lunges straight at Mario, ignoring floors (it flies). */
        const int32_t nx = k->pos[i].x + (int32_t)(((int64_t)dx * k->speed) / dist);
        const int32_t nz = k->pos[i].z + (int32_t)(((int64_t)dz * k->speed) / dist);
        int32_t h;
        if (sm64ds_floor(col, nx, nz, k->pos[i].y + 16 * ONE, &h) &&
            h - k->pos[i].y < 24 * ONE && k->pos[i].y - h < 32 * ONE) {
            k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = h;
        } else {
            k->pos[i].x = nx; k->pos[i].z = nz;   /* airborne lunge */
        }
        k->yaw_live[i] = (int16_t)(((int32_t)sat_atan2_16(dx, dz) * 360) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
