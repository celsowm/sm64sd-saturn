#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>

/* Cannon shutter (CANNON_SHUTTER), from the decomp's
 * daObjCannonShutter_c (d_a_obj_cannon_shutter.cpp): a gate lid over the
 * cannon. StartOpening runs the opening animation until mCannonOpen;
 * the buddy's cutscene waits for that flag before restoring the camera.
 *
 * Saturn: the lid rises 400 DS units over 120 steps (the DS animation
 * length is not tabulated in the port sources), then stays open above
 * the cannon mouth. State lives in vz: 0 closed, 1 opening, 2 open;
 * tm counts opening steps. The buddy reads vz==2 as IsCannonOpen for
 * its linked shutter (param low byte 1, carried in variant).
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define CS_OPEN_STEPS 120u
#define CS_RISE (DSD(400) / (int32_t)CS_OPEN_STEPS)

void sm64ds_cannon_shutter_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        k->vz[i] = 0;
        k->tm[i] = 0;
        k->st[i] = SM64DS_ACTOR_IDLE;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

void sm64ds_cannon_shutter_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                                  const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    (void)col;
    (void)pl;
    (void)hit;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->vz[i] != 1) continue;                    /* closed or open */
        k->pos[i].y += CS_RISE;
        if (++k->tm[i] >= CS_OPEN_STEPS) k->vz[i] = 2;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
