#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Water bomb (WATERBOMB), from the decomp's daWbm_c (d_a_wbm.cpp):
 * gravity -3 units/frame^2, terminal -80; a bomb falls, squashes on
 * landing and hops toward the closest player (0x6000 speed, vertical
 * (count<<13)+0x30000), bursting on the third landing; touching a
 * player hurts for 1 and bursts it.
 *
 * Saturn: only the cannon-fired ballistic bomb is spawned (variant 3
 * param from daCnn's StateFire, treated here with the variant-1
 * land/bounce/burst cycle); the variant 0 dropper and the five burst
 * fragments are not ported. Bursting releases the spawn slot (fragments
 * would need slots of their own).
 *
 * Per-placement state: vx/vz are mSpeedX/mSpeedZ, vy mVertSpeed, ang the
 * heading, tm the bounce count, turn the squash timer (the squash state
 * is turn > 0). Conversions follow bombhei.c.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define WB_SPD(ds) ((int32_t)(((ds) * 3) / 4))          /* DS 20.12 speed -> per-step */
#define WB_ACC(ds) ((int32_t)(((ds) * 3) / 8))          /* DS 20.12 accel -> per-step */
#define WB_GRAV WB_ACC(-0x3000)
#define WB_TERMINAL WB_SPD(-0x50000)
#define WB_CYL_R DSD(40)                    /* mdCcAc_c radius 0x28000 */
#define WB_CYL_H DSD(80)                    /* height 0x50000 */
#define WB_MARIO_R (3 * ONE)
#define WB_MARIO_H (12 * ONE)
#define WB_STEP_UP (6 * ONE)
#define WB_SQUASH_STEPS 12u

static void wb_burst(sm64ds_actor_kind_t* k, uint32_t i) {
    if (i >= k->count) {
        sm64ds_actor_release(k, i);
    } else {
        k->st[i] = SM64DS_ACTOR_DEAD;
    }
    k->vx[i] = k->vy[i] = k->vz[i] = 0;
}

void sm64ds_waterbomb_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        k->ang[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->yaw_live[i] = k->yaw_deg[i];
        k->vx[i] = k->vy[i] = k->vz[i] = 0;
        k->tm[i] = 0;
        k->turn[i] = 0;
        k->vz[i] = 0;
        k->st[i] = SM64DS_ACTOR_IDLE;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

void sm64ds_waterbomb_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                             const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->live; ++i) {
        if (k->st[i] == SM64DS_ACTOR_HIDDEN || k->st[i] == SM64DS_ACTOR_DEAD) continue;

        /* Contact: touching the player hurts for 1 and bursts the bomb. */
        if (!pl->dead) {
            const int32_t dx = mario->x - k->pos[i].x;
            const int32_t dz = mario->z - k->pos[i].z;
            const int32_t dist = sm64ds_actor_dist_xz(dx, dz);
            if (dist < WB_CYL_R + WB_MARIO_R &&
                mario->y < k->pos[i].y + WB_CYL_H &&
                mario->y + WB_MARIO_H > k->pos[i].y - WB_CYL_H && !pl->invuln) {
                ++hit->count;
                if (dist > 0) {
                    hit->push_x += (int32_t)(((int64_t)dx * ONE) / dist);
                    hit->push_z += (int32_t)(((int64_t)dz * ONE) / dist);
                }
                if (1 > hit->damage) hit->damage = 1;
                wb_burst(k, i);
                continue;
            }
        }

        if (k->turn[i] > 0) {
            /* Squash pause, then hop toward the player. */
            if (--k->turn[i] != 0) {
                (void)sm64ds_actor_world_scaled(k, i, ONE);
                continue;
            }
            k->vy[i] = WB_SPD(((int32_t)k->tm[i] << 13) + 0x30000);
            k->ang[i] = sat_atan2_16(mario->x - k->pos[i].x, mario->z - k->pos[i].z);
            k->vx[i] = sat_fx16_mul(sat_sin_deg((int32_t)k->ang[i] * 360), WB_SPD(0x6000));
            k->vz[i] = sat_fx16_mul(sat_cos_deg((int32_t)k->ang[i] * 360), WB_SPD(0x6000));
        }

        k->vy[i] += WB_GRAV;
        if (k->vy[i] < WB_TERMINAL) k->vy[i] = WB_TERMINAL;
        int32_t nx = k->pos[i].x + k->vx[i];
        int32_t nz = k->pos[i].z + k->vz[i];
        int32_t ny = k->pos[i].y + k->vy[i];
        int32_t h;
        int wall = 0;
        if ((k->vx[i] || k->vz[i]) &&
            sm64ds_floor(col, nx, nz, k->pos[i].y + WB_STEP_UP + ONE, &h) &&
            h - k->pos[i].y > WB_STEP_UP) {
            wall = 1;
        } else if (sm64ds_floor(col, nx, nz, ny + WB_STEP_UP, &h)) {
            if (ny <= h && k->vy[i] <= 0) {
                ny = h;
                /* Landing: squash/hop, bursting on the third landing. */
                ++k->tm[i];
                if (k->tm[i] >= 3) {
                    k->pos[i].y = ny;
                    wb_burst(k, i);
                    continue;
                }
                k->vy[i] = 0;
                k->vx[i] = k->vz[i] = 0;
                k->turn[i] = WB_SQUASH_STEPS;
            }
        }
        if (wall) {
            k->pos[i].y = ny;
            wb_burst(k, i);
            continue;
        }
        k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = ny;
        k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
