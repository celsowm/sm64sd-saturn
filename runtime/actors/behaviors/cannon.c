#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Cannon (CANNON), from the decomp's daCnn_c (d_a_cnn.cpp). Variants by
 * spawn param low bits (baked variant):
 *   2: the rideable cannon, sunk in the ground. Touching it (with its
 *      shutter open) climbs the player in: it rises, turns, tilts up,
 *      follows the camera while the player aims (d-pad pitch, camera
 *      yaw), and shoots the rider out at speed 100 when fired, then
 *      sinks home.
 *   0/3: enemy cannons. They ease the barrel to a random aim near home
 *      and, while a player is within 2048 units, fire a water bomb.
 *   1: static display barrel.
 *
 * Saturn adaptations: the barrel pitch/yaw pose bones are not animated
 * (the baked model is posed; yaw_live still turns the whole cannon),
 * recoil/smoke are omitted, the rider stays visible in the muzzle while
 * pinned (the DS hides them inside the barrel), and the shutter gate is
 * the nearest linked shutter being fully open. The rider's aim input
 * arrives through player.cannon_turn/pitch/fire (sim-fed).
 *
 * Per-placement state: ang is mPrevAngleY (barrel yaw), tgt the target
 * yaw, turn the current barrel pitch in DS angle units, vx the target
 * pitch (enemy aim), tm the state timer, vz packs the variant (bits
 * 0-1, mirrored from the baked variant), state (bits 2-3) and load step
 * (bits 4-6). Conversions follow behaviors/bombhei.c.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define CN_SPD(ds) ((int32_t)(((ds) * 3) / 4))          /* DS 20.12 speed -> per-step */

enum { CN_AIM, CN_FIRE, CN_WAIT, CN_LOAD };
#define CN_VAR_BITS 0x3u
#define CN_STATE_BITS 0xCu
#define CN_STEP_BITS 0x70u

#define CN_SUNK DSD(80)                     /* InitResources posY -= 0x50000 */
#define CN_SUNK2 DSD(400)                   /* variant 2 extra 0x190000 */
#define CN_RIDE_LIFT DSD(208)               /* rider pin height 0xd0000 */
#define CN_RISE_STEP DSD(20)                /* 0xa000/frame, per step */
#define CN_SINK_STEP DSD(25)                /* 0x32000/frame, per step */
#define CN_SHOT_SPEED CN_SPD(0x64000)       /* 100.0 */
#define CN_AIM_STEP 0xBB                    /* ApproachLinear 0x100/frame x0.73 */
#define CN_TURN_STEP 0x176                  /* ApproachLinear 0x200/frame x0.73 */
#define CN_FIRE_TIMER 240u                  /* 120 frames x2 */
#define CN_FIRE_LAUNCH_AT 120u              /* timer 60 frames x2 */
#define CN_FIRE_RANGE DSD(2048)             /* 0x800000 */
#define CN_TOUCH_R DSD(80)                  /* variant 2 collider radius 0x50000 */
#define CN_TOUCH_H DSD(300)                 /* collider height 0x12c000 */
#define CN_MARIO_R (3 * ONE)
#define CN_MARIO_H (12 * ONE)

extern sm64ds_actor_kind_t actor_kind_cannon_shutter __attribute__((weak));
extern sm64ds_actor_kind_t actor_kind_waterbomb __attribute__((weak));

static int32_t cn_variant(const sm64ds_actor_kind_t* k, uint32_t i) {
    return k->variant ? (k->variant[i] & 3) : 0;
}
static int32_t cn_spawn_y(const sm64ds_actor_kind_t* k, uint32_t i) {
    return k->positions[i].y - CN_SUNK;
}
static void cn_set_state(sm64ds_actor_kind_t* k, uint32_t i, int32_t state, int32_t step) {
    k->vz[i] = (k->vz[i] & CN_VAR_BITS) | (state << 2) | (step << 4);
}
static int32_t cn_state(const sm64ds_actor_kind_t* k, uint32_t i) {
    return (k->vz[i] >> 2) & 3;
}
static int32_t cn_step(const sm64ds_actor_kind_t* k, uint32_t i) {
    return (k->vz[i] >> 4) & 7;
}

/* The rise finished height: placement Y less the first sink. */
static void cn_pick_aim(sm64ds_actor_kind_t* k, uint32_t i) {
    /* Random pitch 0x1000..0x1fff, heading within a quarter turn of home
     * at least 0x800 from current (PickNextAim). Home is spawn yaw. */
    const uint16_t home = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
    k->vx[i] = 0x1000 + (sm64ds_actor_random16() & 0xFFF);
    uint16_t target;
    do {
        target = (uint16_t)(home + 0xE000 + (sm64ds_actor_random16() & 0x3FFF));
    } while ((int32_t)(int16_t)(target - k->ang[i]) < 0x800 &&
             (int32_t)(int16_t)(target - k->ang[i]) > -0x800);
    k->tgt[i] = target;
}

/* Nearest open linked shutter within reach (the rider gate). */
static int cn_shutter_open(const sm64ds_actor_kind_t* k, uint32_t i) {
    if (!&actor_kind_cannon_shutter) return 1;
    const sm64ds_actor_kind_t* s = &actor_kind_cannon_shutter;
    int32_t best = -1;
    int32_t best_d = 0;
    for (uint32_t j = 0; j < s->count; ++j) {
        if (!s->variant || s->variant[j] != 1) continue;
        if ((s->vz[j] & 0xFF) != 2) continue;
        const int32_t d = sm64ds_actor_dist_xz(s->pos[j].x - k->pos[i].x,
                                               s->pos[j].z - k->pos[i].z);
        if (best < 0 || d < best_d) { best = (int32_t)j; best_d = d; }
    }
    return best >= 0 && best_d < DSD(300);
}

void sm64ds_cannon_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        const int32_t variant = cn_variant(k, i);
        k->pos[i].y -= CN_SUNK;
        if (variant == 2) k->pos[i].y -= CN_SUNK2;
        k->ang[i] = k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->yaw_live[i] = k->yaw_deg[i];
        k->turn[i] = 0x2000;                /* barrel pitch */
        k->vx[i] = 0x2000;                  /* target pitch */
        k->tm[i] = 0;
        k->vz[i] = (uint32_t)variant | ((variant == 2 ? CN_WAIT : CN_AIM) << 2);
        if (variant != 2) cn_pick_aim(k, i);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

/* Launch velocity decomposition shared by the rider shot and water
 * bombs: elevation = 0x4000 - pitch (DS angle units). */
static void cn_launch_vel(uint16_t pitch, uint16_t yaw,
                          int32_t* vx, int32_t* vy, int32_t* vz) {
    const int32_t elev = (int32_t)0x4000 - (int32_t)pitch;
    const int32_t elev_deg = elev * 360 / 65536;
    const int32_t vh = sat_fx16_mul(sat_cos_deg(elev_deg * ONE), CN_SHOT_SPEED);
    *vy = sat_fx16_mul(sat_sin_deg(elev_deg * ONE), CN_SHOT_SPEED);
    *vx = sat_fx16_mul(sat_sin_deg((int32_t)yaw * 360), vh);
    *vz = sat_fx16_mul(sat_cos_deg((int32_t)yaw * 360), vh);
}

void sm64ds_cannon_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                          const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    (void)col;
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        const int32_t variant = cn_variant(k, i);
        if (variant == 1) continue;         /* display barrel */
        const int32_t state = cn_state(k, i);
        const int32_t spawn_y = cn_spawn_y(k, i);

        if (state == CN_AIM) {
            /* Enemy cannon aim (StateAim), then fire (StateFire). */
            const uint16_t prev_ang = k->ang[i];
            k->turn[i] = (uint16_t)sm64ds_actor_approach_ang(k->turn[i],
                                                            (uint16_t)k->vx[i],
                                                            CN_AIM_STEP);
            k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], k->tgt[i], CN_AIM_STEP);
            if (k->turn[i] == (uint16_t)k->vx[i] && k->ang[i] == k->tgt[i]) {
                (void)prev_ang;
                cn_set_state(k, i, CN_FIRE, 0);
                k->tm[i] = CN_FIRE_TIMER;
            }
        } else if (state == CN_FIRE) {
            if (k->tm[i] != 0) --k->tm[i];
            const int32_t d = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x,
                                                    mario->y - k->pos[i].y,
                                                    mario->z - k->pos[i].z);
            if (d < CN_FIRE_RANGE) {
                if (k->tm[i] == CN_FIRE_LAUNCH_AT && &actor_kind_waterbomb) {
                    sm64ds_actor_kind_t* w = &actor_kind_waterbomb;
                    sat_vec3_t mp = k->pos[i];
                    mp.y += DSD(128);
                    const int slot = sm64ds_actor_spawn(w, &mp, k->yaw_live[i]);
                    if (slot >= 0) {
                        int32_t vx, vy, vz;
                        cn_launch_vel(k->turn[i], k->ang[i], &vx, &vy, &vz);
                        w->vx[slot] = vx;
                        w->vy[slot] = vy;
                        w->vz[slot] = vz;
                        w->ang[slot] = k->ang[i];
                        w->tm[slot] = 0;
                        w->turn[slot] = 0;
                    }
                }
                if (k->tm[i] == 0) {
                    cn_set_state(k, i, CN_AIM, 0);
                    cn_pick_aim(k, i);
                }
            }
        } else if (state == CN_WAIT) {
            /* Touch test against the sunken barrel (StateWaitForRider). */
            if (!pl->dead && !pl->grabbed && !pl->thrown && !pl->talking &&
                !pl->swimming && cn_shutter_open(k, i)) {
                const int32_t dx = mario->x - k->pos[i].x;
                const int32_t dz = mario->z - k->pos[i].z;
                /* Cylinder anchored at spawn height: the sunk barrel's
                 * touch zone reaches the ground the player walks on. */
                if (sm64ds_actor_dist_xz(dx, dz) < CN_TOUCH_R + CN_MARIO_R &&
                    mario->y < spawn_y + CN_TOUCH_H &&
                    mario->y + CN_MARIO_H > k->pos[i].y) {
                    cn_set_state(k, i, CN_LOAD, 0);
                    k->tm[i] = 0;
                }
            }
        } else { /* CN_LOAD: rise, turn, tilt, aim, sink */
            const int32_t step = cn_step(k, i);
            if (step < 4 && !(step == 3 && pl->cannon_fire && !hit->player_launched)) {
                /* Rider pinned above the muzzle (not on the fire step:
                 * the launch must win over the carry in the sim). */
                hit->player_carried = 1;
                hit->carry_pos.x = k->pos[i].x;
                hit->carry_pos.z = k->pos[i].z;
                hit->carry_pos.y = k->pos[i].y + CN_RIDE_LIFT;
                if (step < 3) {
                    k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
                }
            }
            if (step == 0) {
                k->pos[i].y += CN_RISE_STEP;
                if (k->pos[i].y >= spawn_y) {
                    k->pos[i].y = spawn_y;
                    cn_set_state(k, i, CN_LOAD, 1);
                    k->tm[i] = 0;
                }
            } else if (step == 1) {
                if (k->tm[i] <= 20) { ++k->tm[i]; }
                else {
                    k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], pl->yaw, CN_TURN_STEP);
                    if (k->ang[i] == pl->yaw) {
                        cn_set_state(k, i, CN_LOAD, 2);
                        k->tm[i] = 0;
                    }
                }
            } else if (step == 2) {
                if (k->tm[i] <= 20) { ++k->tm[i]; }
                else {
                    k->turn[i] = (uint16_t)sm64ds_actor_approach_ang(k->turn[i], 0x2000,
                                                                     CN_TURN_STEP);
                    if (k->turn[i] == 0x2000) {
                        cn_set_state(k, i, CN_LOAD, 3);
                        k->tm[i] = 0;
                    }
                }
            } else if (step == 3) {
                /* Follow the player's facing/camera yaw; pitch by d-pad. */
                k->ang[i] = pl->yaw;
                {
                    int32_t pitch = (int32_t)k->turn[i] +
                                    (int32_t)pl->cannon_pitch * 0x174;
                    if (pitch < 0) pitch = 0;
                    if (pitch > 0x4000) pitch = 0x4000;
                    k->turn[i] = (uint16_t)pitch;
                }
                if (pl->cannon_fire && !hit->player_launched) {
                    int32_t vx, vy, vz;
                    cn_launch_vel(k->turn[i], k->ang[i], &vx, &vy, &vz);
                    hit->player_launched = 1;
                    hit->launch_vx = vx;
                    hit->launch_vy = vy;
                    hit->launch_vz = vz;
                    cn_set_state(k, i, CN_LOAD, 4);
                    k->tm[i] = 0;
                }
            } else if (step == 4) {
                k->pos[i].y -= CN_SINK_STEP;
                k->turn[i] = sm64ds_actor_approach_ang(k->turn[i], 0, 0x5D7);
                {
                    const uint16_t home =
                        (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
                    k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], home, 0x5D7);
                    if (k->turn[i] == 0 && k->ang[i] == home &&
                        k->pos[i].y <= spawn_y - CN_SUNK2) {
                        k->pos[i].y = spawn_y - CN_SUNK2;
                        k->ang[i] = home;
                        cn_set_state(k, i, CN_WAIT, 0);
                    }
                }
            }
        }
        k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
