#include "actors/actor.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Shared helpers for the ported actor behaviors (bombhei.c, kuribo.c,
 * red_bombhei.c): linear approach, angle approach, XZ/XYZ distances and the
 * wander RNG. One copy serves every linked behavior; the DS has one global
 * RandomIntInternal stream, so the single LCG here is also the faithful
 * shape (the sequence itself is not the DS one). */

int32_t sm64ds_actor_approach(int32_t v, int32_t target, int32_t step) {
    if (v < target) { v += step; if (v > target) v = target; }
    else if (v > target) { v -= step; if (v < target) v = target; }
    return v;
}

/* ApproachLinear on an s16 angle: linear, no wrap, like the DS. */
uint16_t sm64ds_actor_approach_ang(uint16_t cur, uint16_t target, int32_t step) {
    return (uint16_t)sm64ds_actor_approach((int16_t)cur, (int16_t)target, step);
}

int32_t sm64ds_actor_dist_xyz(int32_t dx, int32_t dy, int32_t dz) {
    /* Saturating clamp before squaring: the largest threshold any
     * caller compares against is 128 units (BMB_WAKE_DIST), and an
     * unclamped squared sum wraps mod 2^32 at long range, reading as
     * a small distance (false boss-intro trigger observed in probe
     * runs at ~240 units). Clamping each component to 37500 (=146
     * units at this scale) keeps the sum in uint32 range and every
     * threshold comparison exact or safely above threshold. */
    int32_t ax = dx >> 8, ay = dy >> 8, az = dz >> 8;
    if (ax > 37500) ax = 37500; else if (ax < -37500) ax = -37500;
    if (ay > 37500) ay = 37500; else if (ay < -37500) ay = -37500;
    if (az > 37500) az = 37500; else if (az < -37500) az = -37500;
    const uint32_t sum = (uint32_t)(ax * ax) + (uint32_t)(ay * ay) + (uint32_t)(az * az);
    return (int32_t)sat_isqrt32(sum) << 8;
}

int32_t sm64ds_actor_dist_xz(int32_t dx, int32_t dz) {
    return sm64ds_actor_dist_xyz(dx, 0, dz);
}

/* Low WRAM, lazily seeded: an initialized .data word in High WRAM is
 * margin BoB does not have (guarded: host Mach-O rejects ELF sections). */
#if defined(__ELF__)
static uint32_t s_actor_rng __attribute__((section(".wram_l"), aligned(4)));
#else
static uint32_t s_actor_rng;
#endif

uint16_t sm64ds_actor_random16(void) {
    if (s_actor_rng == 0) s_actor_rng = 0x2545f491u;
    s_actor_rng = s_actor_rng * 1664525u + 1013904223u;
    return (uint16_t)(s_actor_rng >> 16);
}

/* Heading slide used by the boss and chomp ports (their UpdatePos mesh
 * movement): advance along ang by vx, gravity on vy, floor snap, wall
 * stop. min_floor (when not INT32_MIN) is an invisible floor plane the
 * actor cannot sink below (the chomp's rest plane); ballistic skips the
 * wall stop (ReturnHome's UpdatePosWithOnlySpeed). */
void sm64ds_actor_slide(sm64ds_actor_kind_t* k, uint32_t i, const sm64ds_collision_t* col,
                        int32_t grav, int32_t terminal, int32_t step_up,
                        int32_t min_floor, int ballistic,
                        int* grounded_out, int* blocked_out) {
    const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
    const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
    int32_t nx = k->pos[i].x + sat_fx16_mul(sn, k->vx[i]);
    int32_t nz = k->pos[i].z + sat_fx16_mul(cs, k->vx[i]);
    int32_t h;
    int blocked = 0, grounded = 0;
    k->vy[i] += grav;
    if (k->vy[i] < terminal) k->vy[i] = terminal;
    int32_t ny = k->pos[i].y + k->vy[i];
    if (!ballistic && k->vx[i] &&
        !(sm64ds_floor(col, nx, nz, k->pos[i].y + step_up + SAT_FX16_ONE, &h) &&
          h - k->pos[i].y < step_up)) {
        nx = k->pos[i].x; nz = k->pos[i].z;
        blocked = 1;
    }
    if (sm64ds_floor(col, nx, nz,
                     (ny > k->pos[i].y ? ny : k->pos[i].y) + step_up, &h)) {
        const int32_t gy = h > min_floor ? h : min_floor;
        if (ny <= gy) { ny = gy; k->vy[i] = 0; grounded = 1; }
    } else if (!blocked) {
        if (min_floor != INT32_MIN) {
            if (ny <= min_floor) { ny = min_floor; k->vy[i] = 0; grounded = 1; }
        } else {
            nx = k->pos[i].x; nz = k->pos[i].z;
        }
    }
    k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = ny;
    k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
    *grounded_out = grounded;
    *blocked_out = blocked;
}
