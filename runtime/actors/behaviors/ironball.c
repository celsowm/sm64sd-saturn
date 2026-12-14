#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE
#define PICKUP_UPDATE_RANGE (48 * ONE)

void sm64ds_actor_behavior_update_ironball(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                            const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    (void)col;
    const sat_vec3_t* feet = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        if (sm64ds_actor_out_of_range(&k->pos[i], feet, PICKUP_UPDATE_RANGE)) continue;
        const int32_t dx = feet->x - k->pos[i].x, dz = feet->z - k->pos[i].z;
        const int32_t dy = feet->y - k->pos[i].y;
        const int32_t ax = dx >> 8, az = dz >> 8;
        const int32_t dist = (int32_t)sat_isqrt32((uint32_t)(ax * ax + az * az)) << 8;
        if (dist < k->radius && dy < 20 * ONE && dy > -16 * ONE) {
            /* decomp CheckContact: any touch hurts the player for 2 (Hurt(pos, 2, ...)). */
            if (!pl->invuln) {
                sm64ds_actor_push_away(hit, dx, dz, dist);
                if (hit->damage < 2) hit->damage = 2;
            }
            continue;
        }
        if (dist >= k->range || dist == 0) continue;
        /* Rolling: constant velocity toward Mario, no floor follow (the
         * spawner aims it down the path). */
        if (k->tm[i] == 0) k->tm[i] = 1;   /* mark as active */
        k->st[i] = SM64DS_ACTOR_CHASING;
        const int32_t nx = k->pos[i].x + (int32_t)(((int64_t)dx * k->speed) / dist);
        const int32_t nz = k->pos[i].z + (int32_t)(((int64_t)dz * k->speed) / dist);
        k->pos[i].x = nx; k->pos[i].z = nz;
        k->yaw_live[i] = (int16_t)((k->yaw_live[i] + 12) % 360);   /* spin */
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
