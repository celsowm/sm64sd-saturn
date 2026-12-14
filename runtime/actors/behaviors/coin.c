#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>

#define ONE SAT_FX16_ONE
#define PICKUP_UPDATE_RANGE (48 * ONE)

void sm64ds_actor_behavior_update_coin(sm64ds_actor_kind_t* k, const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* feet = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;           /* collected */
        if (sm64ds_actor_out_of_range(&k->pos[i], feet, PICKUP_UPDATE_RANGE)) continue;   /* spin only nearby */
        const int32_t dx = feet->x - k->pos[i].x, dz = feet->z - k->pos[i].z;
        const int32_t dy = feet->y - k->pos[i].y;
        if (dx < k->radius && dx > -k->radius && dz < k->radius && dz > -k->radius &&
            dy < 20 * ONE && dy > -12 * ONE) {
            k->st[i] = SM64DS_ACTOR_DEAD;
            hit->coins = (uint8_t)(hit->coins + (k->coin_value ? k->coin_value : 1));
            continue;
        }
        k->yaw_live[i] = (int16_t)((k->yaw_live[i] + 6) % 360);   /* spin */
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
