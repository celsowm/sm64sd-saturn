#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

/* Bob-omb Buddy (RED_BOMBHEI) behavior. Linked only into stages that bake a
 * RED_BOMBHEI kind; the generated actor_red_bombhei.c plugs the entry points
 * into its kind.
 *
 * From the decomp's daRedBombhei_c (d_a_red_bombhei.cpp): the buddy is
 * friendly. Its Behavior (state 0, EnterIdle/UpdateIdle) stands still and,
 * in UpdateModelTransform, turns to face the nearest player when the player
 * is within 300 DS units, approaching the heading at 0x100 a frame. Walking
 * into its talk cylinder starts state 1 (talk); the cannon variants
 * (spawn X-angle low byte 1 = camera pan, 2 = camera cut) then run state 2
 * to open the level's cannon shutter.
 *
 * The Saturn runtime has no talk system and no CANNON/CANNON_SHUTTER
 * objects yet, so only the idle facing is ported: no movement, no fuse, no
 * contact damage. The variant byte the DS reads from the spawn X angle is
 * not carried by the bake (variant is param1 & 7), which does not matter
 * while every variant idles the same way.
 *
 * Units follow behaviors/bombhei.c: distances x 0.064, the per-frame turn
 * step halved with the 0.73 factor, angles 0x10000-per-turn.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define RBH_FACE_DIST DSD(300)              /* HorzDist gate in Behavior */
#define RBH_TURN_FACE 0xBB                  /* DS 0x100 x 0.73 per step */
#define ACTOR_UPDATE_RANGE (200 * ONE)

/* Approach/dist helpers are shared: see behaviors/actor_math.c. */

void sm64ds_red_bombhei_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        k->ang[i] = k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->st[i] = SM64DS_ACTOR_IDLE;
    }
}

void sm64ds_red_bombhei_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                               const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    (void)col;
    (void)hit;                              /* the buddy never hurts the player */
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (sm64ds_actor_out_of_range(&k->pos[i], mario, ACTOR_UPDATE_RANGE)) continue;
        const int32_t dx = mario->x - k->pos[i].x, dz = mario->z - k->pos[i].z;
        if (!pl->dead && sm64ds_actor_dist_xz(dx, dz) < RBH_FACE_DIST) {
            k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], (uint16_t)sat_atan2_16(dx, dz),
                                         RBH_TURN_FACE);
            k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        }
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
