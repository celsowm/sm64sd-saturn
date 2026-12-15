#include "actors/actor.h"
#include "actors/behaviors/behaviors.h"
#include <saturn/core.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE

/* Cheap early-out shared by every per-placement update loop: skip placements
 * farther than `range` from Mario (XZ only). Actors that far away cannot touch
 * him, and skipping them avoids a matrix build per 60 Hz step. */
int sm64ds_actor_out_of_range(const sat_vec3_t* pos, const sat_vec3_t* feet,
                              int32_t range) {
    const int32_t dx = pos->x - feet->x, dz = pos->z - feet->z;
    return dx > range || dx < -range || dz > range || dz < -range;
}

void sm64ds_actor_push_away(sm64ds_actor_hit_t* hit, int32_t dx, int32_t dz, int32_t dist) {
    /* dx/dz point from the actor to the player; push along them. */
    ++hit->count;
    if (!hit->damage) hit->damage = 1;
    if (dist > 0) {
        hit->push_x += (int32_t)(((int64_t)dx * ONE) / dist);
        hit->push_z += (int32_t)(((int64_t)dz * ONE) / dist);
    }
}

void sm64ds_actor_kind_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                              const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    if (k->behavior == SM64DS_ACTOR_BOSS) {
        sm64ds_actor_behavior_update_boss(k,col,pl,hit);
        return;
    }
    if (k->behavior == SM64DS_ACTOR_STAR) {
        sm64ds_actor_behavior_update_star(k,col,pl,hit);
        return;
    }
    if (k->behavior == SM64DS_ACTOR_COIN) {
        sm64ds_actor_behavior_update_coin(k,pl,hit);
        return;
    }
    if (k->behavior == SM64DS_ACTOR_WANWAN) {
        sm64ds_actor_behavior_update_wanwan(k,col,pl,hit);
        return;
    }
    if (k->behavior == SM64DS_ACTOR_IRONBALL) {
        sm64ds_actor_behavior_update_ironball(k,col,pl,hit);
        return;
    }
    if (k->update) { k->update(k, col, pl, hit); return; }
    /* Static kinds (and any kind without a behavior module) do not update. */
}
