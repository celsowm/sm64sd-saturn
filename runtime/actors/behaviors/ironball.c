#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Rolling iron ball (IRONBALL) behavior, ported from the decomp's daIbl_c
 * (d_a_ibl.cpp). Kinds by spawn param low nibble:
 *   0 spawner, 1 free roll, 2 path (slope), 3 off-path roll-off,
 *   4 path (ramps to cap).
 * FreeRoll/RollOff accelerate along the slope by three times the floor
 * normal's XZ each grounded step, Path kinds by one time (kind 2) or ramp
 * the horizontal speed toward the 35-unit cap (kind 4). Contact hurts for
 * 2 (CheckContact). Gravity -4 units/frame^2, terminal -70.
 *
 * Path following uses the level path tables baked into the kind
 * (path_defs/path_nodes from prepare_castle.py): AdvancePath's sign-dot
 * node passing turns the heading (0x800/frame approach) and wraps to
 * roll-off at the path end. Spawner placements are true kind 0
 * dispensers: hidden actors that spawn path balls into runtime slots
 * ([count, acap) of this kind) when the player is far enough below and
 * inside the spawn band, at most 3 live per dispenser, reloading every
 * 0x7f frames. The constants are the sublevel 6 row of InitResources'
 * tables (BoB's sublevel); other sublevels are not baked separately.
 * A spawned ball that breaks releases its slot; directly placed balls
 * stay destroyed (MarkForDestruction). Explosion knock-away (death
 * state 8 with its coin) is approximated by the same break.
 *
 * Per-placement state: vx/vz are mSpeedX/mSpeedZ, vy mVertSpeed, ang the
 * heading (mPrevAngleY), tgt the full spawn param word, tm the spawner
 * countdown, and turn packs the runtime kind (bits 0-2), path node index
 * (bits 3-10) and dispenser placement (bits 11-15, 31 = none). At bake
 * time turn instead carries the raw param (see actor_model.py), which
 * the init hook repacks. Conversions follow behaviors/bombhei.c.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define IB_SPD(ds) ((int32_t)(((ds) * 3) / 4))          /* DS 20.12 speed -> per-step */
#define IB_ACC(ds) ((int32_t)(((ds) * 3) / 8))          /* DS 20.12 accel -> per-step */

enum { IB_SPAWNER, IB_FREE, IB_PATH, IB_ROLLOFF, IB_PATH_RAMP };
#define IB_DISP_NONE 31
#define IB_PACK(kind, node, disp) \
    (((kind) & 7) | (((node) & 0xFF) << 3) | (((disp) & 0x1F) << 11))
#define IB_KIND(t) ((t) & 7)
#define IB_NODE(t) (((t) >> 3) & 0xFF)
#define IB_DISP(t) (((t) >> 11) & 0x1F)

#define IB_GRAV IB_ACC(-0x4000)             /* -4.0 */
#define IB_TERMINAL IB_SPD(-0x46000)        /* -70.0 */
#define IB_ACCEL_X3 IB_ACC(0x3000)          /* floor normal x3 (Fix12 3.0) */
#define IB_ACCEL_X1 IB_ACC(0x1000)          /* floor normal x1 */
#define IB_RAMP_ACC IB_ACC(0x400)           /* kind 4 approach step */
#define IB_CAP_PATH IB_SPD(0x23000)         /* 35.0 */
#define IB_CAP_FREE IB_SPD(0x1C000)         /* 28.0, flat ground */
#define IB_SPAWN_SPEED IB_SPD(0x14000)      /* 20.0, sublevel 6 path start */
#define IB_RESPAWN_STEPS 254u               /* spawner reload 0x7f frames x2 */
#define IB_MAX_LIVE 3                       /* sublevel 6 live cap per dispenser */
#define IB_SPAWN_MIN DSD(1024)              /* sublevel 6 spawn band */
#define IB_SPAWN_MAX DSD(4600)
#define IB_CYL_R DSD(100)                   /* collider radius/height 100 */
#define IB_MARIO_R (3 * ONE)
#define IB_MARIO_H (12 * ONE)
#define IB_STEP_UP (6 * ONE)
#define IB_TURN_STEP 0x5D7                  /* AdvancePath heading approach 0x800 x0.73 */

static int32_t ib_sign(int32_t v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

/* PathDef lookup: packed firstNode | numNodes<<16, or -1 when absent. */
static int ib_path_def(const sm64ds_actor_kind_t* k, uint32_t path_id,
                       uint32_t* first, uint32_t* count) {
    if (!k->path_defs || path_id >= k->path_count) return 0;
    const uint32_t def = k->path_defs[path_id];
    *first = def & 0xFFFF;
    *count = (def >> 16) & 0xFF;
    return *count > 0;
}

/* InitResources path setup: previous node = spawn point, heading to the
 * first node (node 1 when already standing on node 0). */
static void ib_path_init(sm64ds_actor_kind_t* k, uint32_t i, uint32_t path_id) {
    uint32_t first, count;
    if (!ib_path_def(k, path_id, &first, &count)) return;
    const sat_vec3_t* nodes = k->path_nodes + first;
    uint32_t idx = 0;
    if (count > 1 && k->pos[i].x == nodes[0].x && k->pos[i].y == nodes[0].y &&
        k->pos[i].z == nodes[0].z)
        idx = 1;
    const sat_vec3_t* node = &nodes[idx];
    k->ang[i] = sat_atan2_16(node->x - k->pos[i].x, node->z - k->pos[i].z);
    k->turn[i] = (uint16_t)((k->turn[i] & ~0x7F8) | ((idx & 0xFF) << 3));
    const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
    const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
    k->vx[i] = sat_fx16_mul(sn, IB_SPAWN_SPEED);
    k->vz[i] = sat_fx16_mul(cs, IB_SPAWN_SPEED);
}

/* AdvancePath: sign-dot pass test against the segment prev->node.
 * Returns -1 on wrap (path finished), 1 when a node was passed, else 0.
 * *heading_out receives the atan2 heading to the current node. */
static int ib_advance_path(sm64ds_actor_kind_t* k, uint32_t i, uint32_t path_id,
                           uint16_t* heading_out) {
    uint32_t first, count;
    if (!ib_path_def(k, path_id, &first, &count)) return 0;
    const sat_vec3_t* nodes = k->path_nodes + first;
    uint32_t idx = IB_NODE(k->turn[i]);
    if (idx >= count) idx = count - 1;
    const sat_vec3_t* node = &nodes[idx];
    const sat_vec3_t* prev;
    sat_vec3_t spawn;
    if (idx == 0) {
        const uint32_t disp = IB_DISP(k->turn[i]);
        spawn = (disp != IB_DISP_NONE && disp < k->count) ? k->positions[disp]
                                                         : k->positions[i];
        prev = &spawn;
    } else {
        prev = &nodes[idx - 1];
    }
    const int32_t dx = node->x - k->pos[i].x;
    const int32_t dy = node->y - k->pos[i].y;
    const int32_t dz = node->z - k->pos[i].z;
    *heading_out = sat_atan2_16(dx, dz);
    const int32_t dot = ib_sign(node->x - prev->x) * ib_sign(dx) +
                        ib_sign(node->y - prev->y) * ib_sign(dy) +
                        ib_sign(node->z - prev->z) * ib_sign(dz);
    if (dot > 0) return 0;
    ++idx;
    if (idx >= count) {
        k->turn[i] = (uint16_t)((k->turn[i] & ~0x7F8) | (0u << 3));
        return -1;
    }
    k->turn[i] = (uint16_t)((k->turn[i] & ~0x7F8) | ((idx & 0xFF) << 3));
    return 1;
}

static void ib_break(sm64ds_actor_kind_t* k, uint32_t i) {
    if (i >= k->count) {
        sm64ds_actor_release(k, i);         /* spawned ball: free the slot */
    } else {
        k->st[i] = SM64DS_ACTOR_DEAD;       /* placed ball: gone for good */
    }
    k->vx[i] = k->vy[i] = k->vz[i] = 0;
}

void sm64ds_ironball_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        const uint32_t param = k->turn[i];  /* bake-time param carrier */
        const uint32_t kind = param & 0xF;
        k->tgt[i] = (uint16_t)param;
        k->ang[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->yaw_live[i] = k->yaw_deg[i];
        k->vx[i] = k->vy[i] = k->vz[i] = 0;
        k->tm[i] = 0;
        k->turn[i] = IB_PACK(kind, 0, IB_DISP_NONE);
        if (kind == IB_SPAWNER) {
            k->st[i] = SM64DS_ACTOR_HIDDEN; /* dispensers draw nothing */
        } else {
            k->st[i] = SM64DS_ACTOR_IDLE;
            if (kind == IB_PATH || kind == IB_PATH_RAMP)
                ib_path_init(k, i, (param >> 8) & 0xF);
        }
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

/* SpawnerBehavior: countdown, live-cap, player band gates, spawn. */
static void ib_spawner(sm64ds_actor_kind_t* k, uint32_t i, const sm64ds_player_t* pl) {
    if (k->tm[i] != 0) { --k->tm[i]; return; }
    uint32_t live_balls = 0;
    for (uint32_t j = k->count; j < k->acap; ++j) {
        if (IB_DISP(k->turn[j]) == i && k->st[j] != SM64DS_ACTOR_HIDDEN &&
            k->st[j] != SM64DS_ACTOR_DEAD)
            ++live_balls;
    }
    if (live_balls >= IB_MAX_LIVE) return;
    const uint32_t param = k->tgt[i];
    const uint32_t spawned_kind = (param >> 4) & 0xF;
    if (spawned_kind == IB_SPAWNER || spawned_kind > IB_PATH_RAMP) return;
    if (spawned_kind != IB_PATH_RAMP &&
        pl->feet.y >= k->pos[i].y - DSD(40)) return;   /* player must be lower */
    const int32_t dx = pl->feet.x - k->pos[i].x;
    const int32_t dz = pl->feet.z - k->pos[i].z;
    const int32_t dist = sm64ds_actor_dist_xz(dx, dz);
    if (dist < IB_SPAWN_MIN || dist > IB_SPAWN_MAX) return;
    k->tm[i] = IB_RESPAWN_STEPS;
    const int slot = sm64ds_actor_spawn(k, &k->pos[i], k->yaw_deg[i]);
    if (slot < 0) return;
    k->tgt[slot] = (uint16_t)param;
    k->turn[slot] = IB_PACK(spawned_kind, 0, i);
    k->ang[slot] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
    if (spawned_kind == IB_PATH || spawned_kind == IB_PATH_RAMP)
        ib_path_init(k, (uint32_t)slot, (param >> 8) & 0xF);
}

void sm64ds_actor_behavior_update_ironball(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                                          const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->live; ++i) {
        const uint32_t kind = IB_KIND(k->turn[i]);
        if (kind == IB_SPAWNER && i < k->count) {
            ib_spawner(k, i, pl);
            continue;
        }
        if (k->st[i] == SM64DS_ACTOR_HIDDEN || k->st[i] == SM64DS_ACTOR_DEAD) continue;
        const int is_path = kind == IB_PATH || kind == IB_PATH_RAMP;
        const int is_rolloff = kind == IB_ROLLOFF;
        const int accel_unit = is_path && kind != IB_PATH_RAMP ? IB_ACCEL_X1 : IB_ACCEL_X3;

        /* Explosion: the DS enters the knock-away death (state 8); the
         * Saturn approximation is the break cycle above. */
        if (hit->blast_r > 0) {
            const int32_t dx = k->pos[i].x - hit->blast_x;
            const int32_t dy = k->pos[i].y - hit->blast_y;
            const int32_t dz = k->pos[i].z - hit->blast_z;
            if (sm64ds_actor_dist_xyz(dx, dy, dz) < hit->blast_r + IB_CYL_R) {
                ib_break(k, i);
                continue;
            }
        }

        /* Ground probe under the ball (UpdateWallAndFloor's floor half;
         * the wall half is the movement probe below). A rising ball from
         * a roll-off bounce is not grounded. */
        int32_t fh;
        sat_vec3_t fn = {0, ONE, 0};
        int grounded = k->vy[i] <= 0 &&
                       sm64ds_floor_normal(col, k->pos[i].x, k->pos[i].z,
                                           k->pos[i].y + IB_STEP_UP, &fh, &fn) &&
                       k->pos[i].y <= fh + ONE / 16;

        /* Path advance (kinds 2/4): turn toward the node heading; a wrap
         * converts to roll-off (with the 15-unit lift when grounded). */
        if (is_path && k->path_defs) {
            uint16_t heading = k->ang[i];
            const int r = ib_advance_path(k, i, (k->tgt[i] >> 8) & 0xF, &heading);
            if (r < 0) {
                k->turn[i] = (uint16_t)((k->turn[i] & ~7u) | IB_ROLLOFF);
                if (grounded) {
                    k->vy[i] = 0;
                    k->pos[i].y += DSD(15);
                    grounded = 0;
                }
            } else {
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], heading, IB_TURN_STEP);
            }
        }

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
                } else if (kind == IB_FREE && fn.y > ONE - ONE / 256 && hs > IB_CAP_FREE) {
                    /* Free roll on flat ground caps at 28 units/frame. */
                    k->vx[i] = (int32_t)(((int64_t)k->vx[i] * IB_CAP_FREE) / hs);
                    k->vz[i] = (int32_t)(((int64_t)k->vz[i] * IB_CAP_FREE) / hs);
                    hs = IB_CAP_FREE;
                }
                if (hs > 0 && !is_path) k->ang[i] = sat_atan2_16(k->vx[i], k->vz[i]);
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
                    ib_break(k, i);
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

        /* Roll-off breaks below its kill height (direct placements use
         * the DS default 0; path-converted balls share it here). */
        if (is_rolloff && k->pos[i].y < 0) { ib_break(k, i); continue; }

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
