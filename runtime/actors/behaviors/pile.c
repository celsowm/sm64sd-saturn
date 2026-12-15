#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

/* Stump/pile behavior (PILE and the Chain Chomp's WANWAN_STUMP), ported
 * from the decomp's daObjPile_c (d_a_obj_pile.cpp): the pile starts with
 * three steps to sink; a ground pound sinks it one step (60 DS units),
 * with a 0xf-frame attack cooldown (Sink). When no steps are left the DS
 * drops five coins (suppressed for the chomp's busy stump) and notifies
 * the linked tag; the chomp watches mStepsLeft to start its escape demo.
 *
 * Saturn adaptations: there is no coin spawning yet, so a fully sunk pile
 * simply stays sunk (the chomp's stump is read by wanwan.c through its
 * tm array). The mega-hit sink-all and the circle-the-pile coin trick
 * wait on player attack flags and coin spawning. The pound itself is the
 * player's airborne shoulder press (player.h pound_landed, set by
 * play.c on the pound landing step).
 *
 * Per-placement state: tm holds mStepsLeft, turn the attack cooldown in
 * steps. Sinking moves pos.y down, which the baked model follows.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define PILE_SINK DSD(60)                   /* 0x3c000 per step */
#define PILE_COOLDOWN 30u                   /* 0xf frames x2 */
#define PILE_RADIUS DSD(100)                /* pound contact reach (approx.) */
#define PILE_MARIO_R (3 * ONE)

void sm64ds_pile_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        k->tm[i] = 3;                       /* mStepsLeft */
        k->turn[i] = 0;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

void sm64ds_pile_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                        const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    (void)col;
    (void)hit;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->turn[i] != 0) --k->turn[i];
        if (k->tm[i] == 0 || k->turn[i] != 0 || !pl->pound_landed || pl->dead) continue;
        const int32_t dx = pl->feet.x - k->pos[i].x;
        const int32_t dz = pl->feet.z - k->pos[i].z;
        const int32_t dy = pl->feet.y - k->pos[i].y;
        if (sm64ds_actor_dist_xz(dx, dz) < PILE_RADIUS + PILE_MARIO_R &&
            dy > -12 * ONE && dy < 12 * ONE) {
            --k->tm[i];
            k->pos[i].y -= PILE_SINK;
            k->turn[i] = PILE_COOLDOWN;
            (void)sm64ds_actor_world_scaled(k, i, ONE);
        }
    }
}
