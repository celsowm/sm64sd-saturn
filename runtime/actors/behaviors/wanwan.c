#include "actors/behaviors/behaviors.h"

#include <stddef.h>

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Chain Chomp (WANWAN) behavior, ported from the decomp's daWanwan_c
 * (d_a_wanwan.cpp): WAIT -> WALK (hop toward the player at the end of the
 * slack chain) -> ATTACK (aimed lunge at full extension) -> back to WALK,
 * with BOMB_DAMAGE on explosion, GIANT_DAMAGE on a mega hit, and the
 * ESCAPE_DEMO fence-break cutscene. RestrictToChain caps the head to
 * chainExtension*7 + 200 DS units of the spawn point every step.
 *
 * Saturn adaptations: the stump is baked as its own kind
 * (WANWAN_STUMP, derived from the WANWAN placements, sunk by ground
 * pounds via pile.c) and the fence as WANWAN_SHUTTER; the release starts
 * when the stump's steps run out (TryStartReleaseCutscene), hides the
 * fence at the break phase, and plays a simplified escape (hops toward
 * the fence, then gone) without the DS camera cutscene or player lock.
 * The mesh collision of UpdatePos is the floor/wall probe used by the
 * other behavior ports, with the DS rest plane (spawn Y + 200 units) as
 * the minimum floor. The head contact cylinder hurts for 3 in the front
 * 90 degrees (HandleCylinderHit) and is skipped in ESCAPE_DEMO/
 * BOMB_DAMAGE. Explosion damage arrives through hit.blast_* from the
 * Bob-omb port, as the DS explosion flag does.
 *
 * Per-placement state: ang is mAngleY, tgt is mTargetAngY, vx mHorzSpeed,
 * vy mVertSpeed (16.16 per step), tm the action timer in steps, turn the
 * chain extension in DS units x16 (or the release phase speed while
 * broken), vz packs the state (bits 0-2) and mChainBroken (bit 3).
 * Conversions follow behaviors/bombhei.c.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define WW_SPD(ds) ((int32_t)(((ds) * 3) / 4))          /* DS 20.12 speed -> per-step */
#define WW_ACC(ds) ((int32_t)(((ds) * 3) / 8))          /* DS 20.12 accel -> per-step */

enum { WW_WAIT, WW_WALK, WW_ATTACK, WW_ESCAPE, WW_BOMB_DMG, WW_GIANT_DMG };
#define WW_BROKEN 0x8

#define WW_EXT_SLACK_X16 (80 * 16)          /* kChainSlack 0x50000 */
#define WW_EXT_MAX_X16 (100 * 16)           /* kChainMax 0x64000 */
#define WW_REST_LIFT DSD(200)               /* kRestLift 0xc8000 */
#define WW_WAIT_STEPS 240u                  /* 0x78 frames x2 */
#define WW_ATTACK_STEPS 120u                /* 0x3c frames x2 */
#define WW_EXT_SLACK_STEP 32                /* approach 0x1000/frame, x16/step */
#define WW_EXT_MAX_STEP 128                 /* accel approach to max, x16/step */
#define WW_ANGLE_STEP 0x124                 /* DS 0x190 x0.73 */
#define WW_HORZ_DECAY WW_ACC(0x400)         /* DS 0x400/frame */
#define WW_HOP_HORZ WW_SPD(0xA000)          /* ground hop in WALK */
#define WW_HOP_VERT WW_SPD(0x14000)
#define WW_GRAV WW_ACC(-0x2000)
#define WW_GRAV_GIANT WW_ACC(-0xA000)
#define WW_TERMINAL WW_SPD(-0x3C000)
#define WW_LAUNCH_SPEED WW_SPD(0x8C000)     /* ATTACK aim speed 140.0 */
#define WW_LAUNCH_VMIN WW_SPD(0x5000)
#define WW_LAUNCH_VMAX WW_SPD(0x2D000)
#define WW_LUNGE_DIST DSD(1280)             /* 0x500000 */
#define WW_LUNGE_ANGLE 0x800                /* front cone, 0x10000/turn */
#define WW_CYL_R DSD(150)                   /* mdCcAcPos_c radius 0x96000 */
#define WW_MARIO_R (3 * ONE)
#define WW_MARIO_H (12 * ONE)
#define WW_STEP_UP (8 * ONE)

/* The DS ground plane for the chomp: never below spawn Y + rest lift. */
static int32_t ww_rest_y(const sm64ds_actor_kind_t* k, uint32_t i) {
    return k->positions[i].y + WW_REST_LIFT;
}
static int32_t ww_ext_sat(int32_t ext_x16) {
    return (int32_t)(((int64_t)ext_x16 * 4194) / 16);
}

/* Floor the head stands on at (x,z): terrain if found (capped by the step
 * probe), never below the rest plane. Returns 0 when a wall blocks. */
static int ww_ground(const sm64ds_collision_t* col, int32_t x, int32_t z,
                     int32_t y, int32_t ceil_y, int32_t rest_y, int32_t* gy) {
    int32_t h;
    const int32_t ceil = (ceil_y > y ? ceil_y : y) + WW_STEP_UP;
    if (sm64ds_floor(col, x, z, ceil, &h)) {
        if (h - y > WW_STEP_UP) return 0;   /* wall ahead */
        *gy = h > rest_y ? h : rest_y;
    } else {
        *gy = rest_y;
    }
    return 1;
}

/* Baked only in stages with a Chain Chomp (BoB); weak so other stage
 * binaries linking this file keep resolving (checked before use). The
 * stump is the PILE kind's appended WANWAN-derived placement:
 * index pile.count - wanwan.count + i (see prepare_castle.py). */
extern sm64ds_actor_kind_t actor_kind_pile __attribute__((weak));
extern sm64ds_actor_kind_t actor_kind_wanwan_shutter __attribute__((weak));

static const sm64ds_actor_kind_t* ww_fence(void) {
    if (&actor_kind_wanwan_shutter && actor_kind_wanwan_shutter.count > 0)
        return &actor_kind_wanwan_shutter;
    return NULL;
}

/* TryStartReleaseCutscene: the stump has sunk all its steps. */
static int ww_try_release(sm64ds_actor_kind_t* k, uint32_t i) {
    uint32_t stump;
    if (!&actor_kind_pile || actor_kind_pile.count < k->count) return 0;
    stump = actor_kind_pile.count - k->count + i;
    if (actor_kind_pile.tm[stump] != 0) return 0;
    k->vz[i] = WW_ESCAPE | WW_BROKEN;
    k->pos[i].y = ww_rest_y(k, i);
    k->vx[i] = k->vy[i] = 0;
    k->tm[i] = WW_ATTACK_STEPS;
    return 1;
}

static void ww_enter_walk(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & WW_BROKEN) | WW_WALK;
    k->vy[i] = 0;
    k->tm[i] = WW_WAIT_STEPS;
}
static void ww_enter_attack(sm64ds_actor_kind_t* k, uint32_t i, const sat_vec3_t* mario) {
    /* Aim at the player raised 80 units (StateAttackInit). */
    const int32_t dx = mario->x - k->pos[i].x;
    const int32_t dy = (mario->y + DSD(80)) - k->pos[i].y;
    const int32_t dz = mario->z - k->pos[i].z;
    const int32_t hd = sm64ds_actor_dist_xz(dx, dz);
    const int32_t len = sm64ds_actor_dist_xyz(dx, dy, dz);
    k->vz[i] = (k->vz[i] & WW_BROKEN) | WW_ATTACK;
    k->tm[i] = WW_ATTACK_STEPS;
    if (len > 0) {
        int32_t vert = (int32_t)(((int64_t)dy * WW_LAUNCH_SPEED) / len);
        if (vert < WW_LAUNCH_VMIN) vert = WW_LAUNCH_VMIN;
        if (vert > WW_LAUNCH_VMAX) vert = WW_LAUNCH_VMAX;
        k->vy[i] = vert;
        k->vx[i] = (int32_t)(((int64_t)hd * WW_LAUNCH_SPEED) / len);
    }
}
static void ww_enter_bomb_damage(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & WW_BROKEN) | WW_BOMB_DMG;
    k->vy[i] = WW_SPD(0x12C000);            /* 300 units straight up */
    k->tm[i] = WW_ATTACK_STEPS;
}
static void ww_enter_giant_damage(sm64ds_actor_kind_t* k, uint32_t i, const sm64ds_player_t* pl)
    __attribute__((unused));
static void ww_enter_giant_damage(sm64ds_actor_kind_t* k, uint32_t i, const sm64ds_player_t* pl) {
    k->vz[i] = (k->vz[i] & WW_BROKEN) | WW_GIANT_DMG;
    k->ang[i] = k->tgt[i] = pl->yaw;
    k->tm[i] = WW_ATTACK_STEPS;
    k->vx[i] = WW_SPD(0x64000);             /* kChainMax as speed */
    k->vy[i] = WW_SPD(0xC8000);             /* kRestLift as speed */
}

void sm64ds_wanwan_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        const int32_t rest_y = ww_rest_y(k, i);
        if (k->pos[i].y < rest_y) k->pos[i].y = rest_y;
        k->ang[i] = k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->vx[i] = k->vy[i] = 0;
        k->vz[i] = WW_WALK;                 /* SetState(1) in InitResources */
        k->tm[i] = WW_WAIT_STEPS;
        k->turn[i] = WW_EXT_SLACK_X16;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

void sm64ds_actor_behavior_update_wanwan(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                                        const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        const sat_vec3_t pivot = k->positions[i];
        const int32_t rest_y = ww_rest_y(k, i);
        int32_t state = k->vz[i] & 0x7;
        const int broken = (k->vz[i] & WW_BROKEN) != 0;

        /* Behavior ground clamp (rest plane), before the state handler. */
        int32_t gy;
        int grounded = 0;
        if (ww_ground(col, k->pos[i].x, k->pos[i].z, k->pos[i].y, k->pos[i].y, rest_y, &gy)) {
            if (k->pos[i].y <= gy + ONE / 16) {
                k->pos[i].y = gy;
                grounded = 1;
            }
        }

        /* Explosion (HIT_EXPLOSION / Bob-omb contact in the DS): bomb
         * damage, skipped while escaping or already bomb-damaged. */
        if (hit->blast_r > 0 && state != WW_ESCAPE && state != WW_BOMB_DMG) {
            const int32_t dx = k->pos[i].x - hit->blast_x;
            const int32_t dy = k->pos[i].y - hit->blast_y;
            const int32_t dz = k->pos[i].z - hit->blast_z;
            if (sm64ds_actor_dist_xyz(dx, dy, dz) < hit->blast_r + WW_CYL_R) {
                ww_enter_bomb_damage(k, i);
                state = WW_BOMB_DMG;
            }
        }

        /* TryStartReleaseCutscene gates WALK/ATTACK (stump fully sunk). */
        if ((state == WW_WALK || state == WW_ATTACK) && ww_try_release(k, i))
            state = WW_ESCAPE;

        /* State handler. */
        if (state == WW_WAIT) {
            k->vy[i] = 0;
            if (k->tm[i] != 0 && --k->tm[i] == 0) ww_enter_walk(k, i);
        } else if (state == WW_WALK) {
            if (k->tm[i] != 0) --k->tm[i];
            k->turn[i] = (uint16_t)sm64ds_actor_approach(k->turn[i], WW_EXT_SLACK_X16,
                                                         WW_EXT_SLACK_STEP);
            k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], k->tgt[i], WW_ANGLE_STEP);
            k->vx[i] = sm64ds_actor_approach(k->vx[i], 0, WW_HORZ_DECAY);
            if (grounded) {
                const int32_t dx = mario->x - k->pos[i].x;
                const int32_t dy = mario->y - k->pos[i].y;
                const int32_t dz = mario->z - k->pos[i].z;
                const int32_t adiff = (int32_t)(int16_t)(sat_atan2_16(dx, dz) - k->ang[i]);
                k->tgt[i] = sat_atan2_16(dx, dz);
                k->vx[i] = WW_HOP_HORZ;
                k->vy[i] = WW_HOP_VERT;
                if (!pl->dead && k->tm[i] == 0 &&
                    sm64ds_actor_dist_xyz(dx, dy, dz) < WW_LUNGE_DIST &&
                    (adiff > -WW_LUNGE_ANGLE && adiff < WW_LUNGE_ANGLE))
                    ww_enter_attack(k, i, mario);
            }
        } else if (state == WW_ATTACK) {
            const int reached = k->turn[i] >= WW_EXT_MAX_X16;
            if (!reached) {
                k->turn[i] = (uint16_t)sm64ds_actor_approach(k->turn[i], WW_EXT_MAX_X16,
                                                             WW_EXT_MAX_STEP);
            } else if (k->tm[i] != 0) {
                --k->tm[i];
            } else {
                ww_enter_walk(k, i);
            }
        } else if (state == WW_BOMB_DMG) {
            if (k->turn[i] < WW_EXT_MAX_X16) {
                k->turn[i] = (uint16_t)sm64ds_actor_approach(k->turn[i], WW_EXT_MAX_X16,
                                                             WW_EXT_MAX_STEP);
            } else if (k->tm[i] != 0) {
                --k->tm[i];
            } else {
                ww_enter_walk(k, i);
            }
        } else if (state == WW_GIANT_DMG) {
            if (grounded) k->vy[i] = k->vx[i];
            k->vx[i] = sm64ds_actor_approach(k->vx[i], 0, WW_ACC(0x2000));
            if (k->tm[i] != 0 && --k->tm[i] == 0) ww_enter_walk(k, i);
        } else { /* WW_ESCAPE: simplified fence-break phases (no camera
                  * cutscene or player lock); hops toward the fence, breaks
                  * it at the phase break, then gone (MarkForDestruction). */
            const int32_t phase = (k->vz[i] >> 4) & 0x7;
            const sm64ds_actor_kind_t* fence = ww_fence();
            if (grounded && phase < 3) {
                const int32_t dx = fence ? fence->pos[0].x - k->pos[i].x
                                         : k->pos[i].x - pivot.x;
                const int32_t dz = fence ? fence->pos[0].z - k->pos[i].z
                                         : k->pos[i].z - pivot.z;
                k->tgt[i] = sat_atan2_16(dx, dz);
                k->ang[i] = k->tgt[i];
                k->vx[i] = WW_SPD(0x1E000);
                k->vy[i] = WW_SPD(0x32000);
                k->vz[i] = (k->vz[i] & ~0x70) | ((phase + 1) << 4);
            } else if (phase == 3) {
                if (fence) fence->st[0] = SM64DS_ACTOR_HIDDEN;   /* Break() */
                k->vz[i] = (k->vz[i] & ~0x70) | (4 << 4);
                k->tm[i] = WW_ATTACK_STEPS;
            } else if (phase >= 4) {
                if (k->tm[i] != 0 && --k->tm[i] == 0) {
                    k->st[i] = SM64DS_ACTOR_DEAD;
                    k->tm[i] = 60000;
                }
            }
        }
        state = k->vz[i] & 0x7;

        /* UpdatePos via the shared slide (gravity per state, none in
         * ATTACK/BOMB_DAMAGE; rest plane is the minimum floor). */
        {
            const int32_t grav = state == WW_ATTACK || state == WW_BOMB_DMG ? 0
                                 : state == WW_GIANT_DMG ? WW_GRAV_GIANT : WW_GRAV;
            int g2, b2;
            sm64ds_actor_slide(k, i, col, grav, WW_TERMINAL, WW_STEP_UP, rest_y, 0, &g2, &b2);
        }

        /* HandleCylinderHit player contact: front-half hurt for 3.
         * Skipped in ESCAPE_DEMO and BOMB_DAMAGE (state-3 <= 1 early out). */
        if (!pl->dead && state != WW_ESCAPE && state != WW_BOMB_DMG) {
            const int32_t dx = mario->x - k->pos[i].x;
            const int32_t dz = mario->z - k->pos[i].z;
            const int32_t top = k->pos[i].y - DSD(50);
            const int32_t bottom = k->pos[i].y - DSD(350);
            if (sm64ds_actor_dist_xz(dx, dz) < WW_CYL_R + WW_MARIO_R &&
                mario->y < top && mario->y + WW_MARIO_H > bottom) {
                const int32_t adiff =
                    (int32_t)(int16_t)(sat_atan2_16(dx, dz) - k->ang[i]);
                if (adiff > -0x4000 && adiff < 0x4000 && !pl->invuln) {
                    const int32_t dist = sm64ds_actor_dist_xz(dx, dz);
                    ++hit->count;
                    if (dist > 0) {
                        hit->push_x += (int32_t)(((int64_t)dx * ONE) / dist);
                        hit->push_z += (int32_t)(((int64_t)dz * ONE) / dist);
                    }
                    if (3 > hit->damage) hit->damage = 3;
                }
            }
        }

        /* RestrictToChain: cap the head inside the leash sphere. */
        if (!broken) {
            const int32_t lim = ww_ext_sat(k->turn[i]) * 7 + WW_REST_LIFT;
            const int32_t dx = k->pos[i].x - pivot.x;
            const int32_t dy = k->pos[i].y - pivot.y;
            const int32_t dz = k->pos[i].z - pivot.z;
            const int32_t len = sm64ds_actor_dist_xyz(dx, dy, dz);
            if (len > lim && len > 0) {
                k->pos[i].x = pivot.x + (int32_t)(((int64_t)dx * lim) / len);
                k->pos[i].y = pivot.y + (int32_t)(((int64_t)dy * lim) / len);
                k->pos[i].z = pivot.z + (int32_t)(((int64_t)dz * lim) / len);
                if (state == WW_ATTACK && k->turn[i] >= WW_EXT_MAX_X16) {
                    k->vx[i] = 0;
                    k->vy[i] = 0;
                }
            }
        }
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
