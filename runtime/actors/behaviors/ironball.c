#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Rolling iron ball (IRONBALL) behavior, ported from the decomp's daIbl_c
 * (d_a_ibl.cpp). Kinds by param1 low nibble (the baked variant):
 *   0 spawner, 1 free roll, 2 path (slope), 3 off-path roll-off,
 *   4 path (ramps to cap).
 * FreeRoll/RollOff accelerate along the slope by three times the floor
 * normal's XZ each grounded step, Path kinds by one time (kind 2) or ramp
 * the horizontal speed toward the 35-unit cap (kind 4). Contact hurts for
 * 2 (CheckContact). Gravity -4 units/frame^2, terminal -70.
 *
 * Saturn adaptations: the level path data AdvancePath follows is not
 * baked, and there are no runtime spawn slots for the kind 0 spawner.
 * BoB's two spawner placements therefore behave as their spawned kind 2
 * balls would on the open slope: they start rolling from the dispenser
 * with the default 10-unit starting speed, follow the slope physics,
 * break at the bottom of the run (800 units below the dispenser, a wall,
 * or an explosion) and respawn at the dispenser after the DS spawner
 * reload (0x7f frames). Directly placed balls (kinds 1-4) stay destroyed
 * when broken, as MarkForDestruction does in the DS; a direct kind 3
 * breaks below y = 0 (the DS mKillY default). Explosion knock-away
 * (death state 8 with its coin) is approximated by the same break.
 * Wall reflection has no wall normal in the Saturn collision API, so the
 * velocity simply reverses.
 *
 * Per-placement state: vx/vz are mSpeedX/mSpeedZ, vy mVertSpeed, ang the
 * heading (mPrevAngleY), tgt the spawn heading, tm the respawn countdown
 * while broken. Conversions follow behaviors/bombhei.c.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define IB_SPD(ds) ((int32_t)(((ds) * 3) / 4))          /* DS 20.12 speed -> per-step */
#define IB_ACC(ds) ((int32_t)(((ds) * 3) / 8))          /* DS 20.12 accel -> per-step */

enum { IB_SPAWNER, IB_FREE, IB_PATH, IB_ROLLOFF, IB_PATH_RAMP };

#define IB_GRAV IB_ACC(-0x4000)             /* -4.0 */
#define IB_TERMINAL IB_SPD(-0x46000)        /* -70.0 */
#define IB_ACCEL_X3 IB_ACC(0x3000)          /* floor normal x3 (Fix12 3.0) */
#define IB_ACCEL_X1 IB_ACC(0x1000)          /* floor normal x1 */
#define IB_RAMP_ACC IB_ACC(0x400)           /* kind 4 approach step */
#define IB_CAP_PATH IB_SPD(0x23000)         /* 35.0 */
#define IB_CAP_FREE IB_SPD(0x1C000)         /* 28.0, flat ground */
#define IB_SPAWN_SPEED IB_SPD(0xA000)       /* 10.0 default path start */
#define IB_RESPAWN_STEPS 254u               /* spawner reload 0x7f frames x2 */
#define IB_CYL_R DSD(100)                   /* collider radius/height 100 */
#define IB_MARIO_R (3 * ONE)
#define IB_MARIO_H (12 * ONE)
#define IB_STEP_UP (6 * ONE)
#define IB_SPAWN_DROP DSD(800)              /* spawner-ball break depth (adaptation) */

static void ib_reset_ball(sm64ds_actor_kind_t* k, uint32_t i, uint8_t kind) {
    k->pos[i] = k->positions[i];
    k->ang[i] = k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
    k->yaw_live[i] = k->yaw_deg[i];
    k->st[i] = SM64DS_ACTOR_IDLE;
    /* Path balls start at the default 10-unit speed along their heading
     * (InitResources sublevel table; BoB takes the default branch). */
    if (kind == IB_SPAWNER || kind == IB_PATH || kind == IB_PATH_RAMP) {
        k->vx[i] = sat_fx16_mul(sat_sin_deg((int32_t)k->ang[i] * 360), IB_SPAWN_SPEED);
        k->vz[i] = sat_fx16_mul(sat_cos_deg((int32_t)k->ang[i] * 360), IB_SPAWN_SPEED);
    } else {
        k->vx[i] = k->vz[i] = 0;
    }
    k->vy[i] = 0;
    k->tm[i] = 0;
    (void)sm64ds_actor_world_scaled(k, i, ONE);
}

static void ib_break(sm64ds_actor_kind_t* k, uint32_t i, uint8_t kind) {
    k->st[i] = SM64DS_ACTOR_DEAD;
    /* Spawner balls are replaced by their dispenser (0x7f-frame reload);
     * directly placed balls are gone for good (MarkForDestruction). */
    k->tm[i] = kind == IB_SPAWNER ? IB_RESPAWN_STEPS : 60000u;
    k->vx[i] = k->vy[i] = k->vz[i] = 0;
}

void sm64ds_ironball_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) ib_reset_ball(k, i, k->variant[i]);
}

void sm64ds_actor_behavior_update_ironball(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                                          const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        const uint8_t kind = k->variant[i];
        if (k->st[i] == SM64DS_ACTOR_DEAD) {
            if (--k->tm[i] == 0) ib_reset_ball(k, i, kind);
            continue;
        }
        /* Kind 2/4 path following is pending path-data bake (see header);
         * kinds 0 (spawner-as-ball), 2 and 4 roll like path balls on the
         * slope, kind 1 free-rolls, kind 3 rolls off. */
        const int is_path = kind == IB_SPAWNER || kind == IB_PATH || kind == IB_PATH_RAMP;
        const int is_rolloff = kind == IB_ROLLOFF;
        const int accel_unit = is_path && kind != IB_PATH_RAMP ? IB_ACCEL_X1 : IB_ACCEL_X3;

        /* Explosion: the DS enters the knock-away death (state 8); the
         * Saturn approximation is the break cycle above. */
        if (hit->blast_r > 0) {
            const int32_t dx = k->pos[i].x - hit->blast_x;
            const int32_t dy = k->pos[i].y - hit->blast_y;
            const int32_t dz = k->pos[i].z - hit->blast_z;
            if (sm64ds_actor_dist_xyz(dx, dy, dz) < hit->blast_r + IB_CYL_R) {
                ib_break(k, i, kind);
                continue;
            }
        }

        /* Ground probe under the ball (UpdateWallAndFloor's floor half;
         * the wall half is the movement probe below). A rising ball from
         * a roll-off bounce is not grounded. */
        int32_t fh;
        sat_vec3_t fn = {0, ONE, 0};
        const int grounded = k->vy[i] <= 0 &&
                             sm64ds_floor_normal(col, k->pos[i].x, k->pos[i].z,
                                                 k->pos[i].y + IB_STEP_UP, &fh, &fn) &&
                             k->pos[i].y <= fh + ONE / 16;
        if (grounded) {
            k->pos[i].y = fh;
            if (kind == IB_PATH_RAMP) {
                /* Ramp horizontal speed toward the cap along the heading. */
                int32_t hs = sm64ds_actor_dist_xz(k->vx[i], k->vz[i]);
                hs = sm64ds_actor_approach(hs, IB_CAP_PATH, IB_RAMP_ACC);
                const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
                const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
                k->vx[i] = sat_fx16_mul(sn, hs);
                k->vz[i] = sat_fx16_mul(cs, hs);
            } else {
                k->vx[i] += sat_fx16_mul(fn.x, accel_unit);
                k->vz[i] += sat_fx16_mul(fn.z, accel_unit);
                int32_t hs = sm64ds_actor_dist_xz(k->vx[i], k->vz[i]);
                if (is_path) {
                    if (hs > IB_CAP_PATH) {
                        k->vx[i] = (int32_t)(((int64_t)k->vx[i] * IB_CAP_PATH) / hs);
                        k->vz[i] = (int32_t)(((int64_t)k->vz[i] * IB_CAP_PATH) / hs);
                        hs = IB_CAP_PATH;
                    }
                } else if (fn.y > ONE - ONE / 256 && hs > IB_CAP_FREE) {
                    /* Free roll on flat ground caps at 28 units/frame. */
                    k->vx[i] = (int32_t)(((int64_t)k->vx[i] * IB_CAP_FREE) / hs);
                    k->vz[i] = (int32_t)(((int64_t)k->vz[i] * IB_CAP_FREE) / hs);
                    hs = IB_CAP_FREE;
                }
                if (hs > 0) k->ang[i] = sat_atan2_16(k->vx[i], k->vz[i]);
            }
            /* Slope-follow vertical speed (UpdateWallAndFloor):
             * -(slope + 8) with slope = (n.x*vx + n.z*vz) / n.y. */
            if (fn.y > ONE / 2) {
                const int64_t slope = (((int64_t)fn.x * k->vx[i] + (int64_t)fn.z * k->vz[i]) >> 16) * ONE / fn.y;
                k->vy[i] = (int32_t)(-slope) - IB_SPD(0x8000);
            } else {
                k->vy[i] = 0;
            }
        } else {
            k->vy[i] += IB_GRAV;
            if (k->vy[i] < IB_TERMINAL) k->vy[i] = IB_TERMINAL;
        }

        const int was_airborne = !grounded;

        /* Integrate with only speed, stopping at walls. */
        {
            int32_t nx = k->pos[i].x + k->vx[i];
            int32_t nz = k->pos[i].z + k->vz[i];
            int32_t ny = k->pos[i].y + k->vy[i];
            int32_t th;
            sat_vec3_t tn;
            int wall = 0;
            if ((k->vx[i] || k->vz[i]) &&
                sm64ds_floor_normal(col, nx, nz,
                                    (ny > k->pos[i].y ? ny : k->pos[i].y) + IB_STEP_UP + ONE,
                                    &th, &tn) &&
                th - k->pos[i].y > IB_STEP_UP) {
                wall = 1;
            } else if (sm64ds_floor_normal(col, nx, nz,
                                           (ny > k->pos[i].y ? ny : k->pos[i].y) + IB_STEP_UP + ONE,
                                           &th, &tn)) {
                if (ny <= th && k->vy[i] <= 0) {
                    ny = th;
                    /* Roll-off touchdown: the probe's slope vertical speed
                     * below -8 units rebounds at 1.5x (RollOffBehavior). */
                    if (was_airborne && is_rolloff && tn.y > ONE / 2) {
                        const int64_t slope = (((int64_t)tn.x * k->vx[i] +
                                                (int64_t)tn.z * k->vz[i]) >> 16) * ONE / tn.y;
                        const int32_t slope_v = (int32_t)(-slope) - IB_SPD(0x8000);
                        if (slope_v < -IB_SPD(0x8000))
                            k->vy[i] = (int32_t)(-(int64_t)slope_v * 3 / 2);
                    }
                }
            }
            if (wall) {
                if (is_rolloff) {
                    ib_break(k, i, kind);
                    continue;
                }
                /* Free/path roll: reflect (velocity reverses without a
                 * wall normal) and stay this step. */
                k->vx[i] = -k->vx[i];
                k->vz[i] = -k->vz[i];
                if (k->vx[i] || k->vz[i]) k->ang[i] = sat_atan2_16(k->vx[i], k->vz[i]);
            } else {
                k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = ny;
            }
            k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        }

        /* Break conditions: roll-off below its kill height, spawner balls
         * at the bottom of their run. */
        if (is_rolloff && k->pos[i].y < 0) { ib_break(k, i, kind); continue; }
        if (kind == IB_SPAWNER && k->pos[i].y < k->positions[i].y - IB_SPAWN_DROP) {
            ib_break(k, i, kind);
            continue;
        }

        /* CheckContact: any non-vanish player touch hurts for 2. */
        if (!pl->dead) {
            const int32_t dx = mario->x - k->pos[i].x;
            const int32_t dz = mario->z - k->pos[i].z;
            const int32_t dist = sm64ds_actor_dist_xz(dx, dz);
            if (dist < IB_CYL_R + IB_MARIO_R &&
                mario->y < k->pos[i].y + IB_CYL_R &&
                mario->y + IB_MARIO_H > k->pos[i].y - IB_CYL_R && !pl->invuln) {
                ++hit->count;
                if (dist > 0) {
                    hit->push_x += (int32_t)(((int64_t)dx * ONE) / dist);
                    hit->push_z += (int32_t)(((int64_t)dz * ONE) / dist);
                }
                if (2 > hit->damage) hit->damage = 2;
            }
        }
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
