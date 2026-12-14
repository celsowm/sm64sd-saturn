#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE

void sm64ds_actor_behavior_update_star(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                        const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    /* The boss unlock pointer is the boss kind's `defeated` byte (generated
     * `.unlock`); the boss update sets it when hp reaches 0. A star with no
     * unlock (star_bit only) is always visible. */
    const int unlocked = !k->unlock || *k->unlock;
    const int32_t far = (int32_t)k->max_depth * ONE;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;           /* collected */
        if (k->st[i] == SM64DS_ACTOR_HIDDEN) {
            if (!unlocked) continue;
            k->st[i] = SM64DS_ACTOR_IDLE;
        }
        if (k->star_bit && k->tm[i] == 0) {
            /* Dropped at the boss defeat spot, once. */
            sat_vec3_t drop_position;
            if (sm64ds_actor_boss_death_position(&drop_position)) {
                k->pos[i] = drop_position;
                k->pos[i].y += (int32_t)(8*ONE);
            }
            k->tm[i] = 1;
            (void)sm64ds_actor_world_scaled(k, i, ONE);
        }
        /* A dropped star homes slowly toward Mario so he can always reach it
         * on foot (the DS star bobs in place; this is a port concession). */
        if (k->star_bit && k->tm[i] == 1) {
            const int32_t hdx = pl->feet.x - k->pos[i].x;
            const int32_t hdz = pl->feet.z - k->pos[i].z;
            const int32_t adx = hdx < 0 ? -hdx : hdx;
            const int32_t adz = hdz < 0 ? -hdz : hdz;
            if (adx > 4 * ONE || adz > 4 * ONE) {
                k->pos[i].x += adx > adz ? (hdx < 0 ? -ONE / 2 : ONE / 2) : 0;
                k->pos[i].z += adz >= adx ? (hdz < 0 ? -ONE / 2 : ONE / 2) : 0;
                int32_t fh;
                if (sm64ds_floor(col, k->pos[i].x, k->pos[i].z,
                                 k->pos[i].y + 8 * ONE, &fh) &&
                    fh - k->pos[i].y < 6 * ONE && k->pos[i].y - fh < 24 * ONE)
                    k->pos[i].y = fh;
                (void)sm64ds_actor_world_scaled(k, i, ONE);
            }
        }
        const int32_t dx = pl->feet.x - k->pos[i].x, dz = pl->feet.z - k->pos[i].z;
        const int32_t dy = pl->feet.y - k->pos[i].y;
        if (dx < k->radius && dx > -k->radius && dz < k->radius && dz > -k->radius &&
            dy < 32 * ONE && dy > -24 * ONE) {
            k->st[i] = SM64DS_ACTOR_DEAD;
            ++hit->stars;
            /* Star 1 of Bob-omb Battlefield opens the exit: the castle side
             * learns the course is cleared through the warp arg's star bits
             * (see stage_handoff_t::star_bits). */
            hit->star_index = 1;
            hit->star_bit = 1u << (k->star_bit ? (k->star_bit - 1u) : 0u);
        }
        k->yaw_live[i] = (int16_t)((k->yaw_live[i] + 3) % 360);   /* spin */
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
