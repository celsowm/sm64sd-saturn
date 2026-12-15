#include "actors/actor.h"
#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Bob-omb behavior. Linked only into stages that bake a BOMBHEI kind; the
 * generated actor_bombhei.c plugs the three entry points into its kind. */
#define ONE SAT_FX16_ONE

/* Bob-omb constants, converted from the decomp (see update_bombhei). */
#define DSD(u) ((int32_t)((u) * 4194))                 /* DS units -> 16.16 */
#define BMB_WALK 0x3c00          /* 0x5000 */
#define BMB_WALK_ACC 0x100       /* 0x2aa */
#define BMB_CHASE 0xc000         /* 0x10000 */
#define BMB_CHASE_ACC 0x600      /* 0x1000 */
#define BMB_GRAVITY (-0xc00)     /* -0x2000 */
#define BMB_TERMINAL (-0x29400)  /* -0x37000 */
#define BMB_HOP 0xf000           /* 0x14000 */
#define BMB_THROW_H 0x1e000      /* 0x28000, carrier param 0 */
#define BMB_THROW_V 0x7800       /* 0xa000 */
/* Turn rates (DS 0x200 / 0x400 / 0x800 per frame). The player port runs its
 * speeds 1.46 x faster per step than a plain KCL-scaled conversion, so a
 * plain halving would widen every turning circle by the same factor; the
 * angle steps carry that factor too, which keeps the DS turning radius. */
#define BMB_TURN_HOME 0x175      /* 0x200 */
#define BMB_TURN_SLOW 0x2ea      /* 0x400, no one to chase */
#define BMB_TURN_FAST 0x5d5      /* 0x800 */
#define BMB_NOTICE_DIST DSD(400)     /* 0x190000 */
#define BMB_NOTICE_ANGLE 0x2000
#define BMB_STRAY DSD(1280)          /* 0x500000: walks home beyond this */
#define BMB_WAKE_DIST DSD(2000)      /* 0x7d0000: dormant until Mario is this far */
#define BMB_FUSE_STEPS 300u          /* 0x96 frames */
#define BMB_TURN_STEPS 1024u         /* 0x200 frames */
#define BMB_CYL_R DSD(60)            /* 0x3c000 */
#define BMB_CYL_H DSD(80)            /* 0x50000 */
#define BMB_STEP_UP (6 * ONE)        /* tallest ledge it walks onto */
#define BMB_MARIO_R (3 * ONE)        /* the player's collision radius */
#define BMB_MARIO_H (12 * ONE)       /* the player's body height */



#define ACTOR_UPDATE_RANGE (200 * ONE)
/* ---------------------------------------------------------------------------
 * Bob-omb (BOMBHEI), ported from the decomp's daBmb_c (d_a_bmb.cpp).
 *
 * DS units become Saturn units three ways, matching the player port:
 *   - a distance in DS world units is x 0.064 (KCL scale);
 *   - a DS 20.12 speed is 3/4 of itself in 16.16 per 60 Hz step, an
 *     acceleration 3/8 (the DS game logic runs one frame per two steps);
 *   - a DS frame count, and a per-frame angle step, double / halve.
 * mState arms: 0 walk, 1 turn, 2 hop, 3 carried, 4 thrown, 5 dormant. They
 * live in the low byte of vz; bit 8 is mChasePlayer. `st` only says whether
 * the placement is drawn (IDLE) or not (HIDDEN while dormant).
 * ------------------------------------------------------------------------ */
enum { BMB_WALKING, BMB_TURNING, BMB_HOPPING, BMB_CARRIED, BMB_THROWN, BMB_DORMANT };
#define BMB_CHASE_BIT 0x100

/* Approach/dist/RNG helpers are shared: see behaviors/actor_math.c. */
static uint16_t bmb_angle_diff(uint16_t a, uint16_t b) {
    int32_t d = (int16_t)(uint16_t)(a - b);
    return (uint16_t)(d < 0 ? -d : d);
}

/* func_ov102_0214b384: the fuse only ever shortens. */
static void bmb_light_fuse(sm64ds_actor_kind_t* k, uint32_t i, uint16_t steps) {
    if (k->tm[i] == 0 || k->tm[i] > steps) k->tm[i] = steps;
}

/* func_ov102_0214c0b8: back to the walk. */
static void bmb_walk(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & BMB_CHASE_BIT) | BMB_WALKING;
    k->vx[i] = k->variant[i] == 1 ? 0 : BMB_WALK;
    k->turn[i] = BMB_TURN_STEPS;
}

/* func_ov102_0214beb4: start turning toward Mario, or toward home with a
 * random kick when nobody is being chased. */
static void bmb_start_turn(sm64ds_actor_kind_t* k, uint32_t i, const sat_vec3_t* mario) {
    k->vz[i] = (k->vz[i] & BMB_CHASE_BIT) | BMB_TURNING;
    if (k->vz[i] & BMB_CHASE_BIT) {
        k->tgt[i] = sat_atan2_16(mario->x - k->pos[i].x, mario->z - k->pos[i].z);
        return;
    }
    const sat_vec3_t home = k->positions[i];
    k->tgt[i] = sat_atan2_16(home.x - k->pos[i].x, home.z - k->pos[i].z);
    if (sm64ds_actor_dist_xyz(k->pos[i].x - home.x, k->pos[i].y - home.y, k->pos[i].z - home.z) >= BMB_STRAY) return;
    k->tgt[i] = (uint16_t)(k->tgt[i] + sm64ds_actor_random16());
}

/* First-detonation coin flags per placement (mCoinType in the DS).
 * One BOMBHEI kind per stage binary; placements past the table are
 * coin-capable but unflagged (they would re-drop each detonation). */
#if defined(__ELF__)
static uint8_t s_bmb_coin_done[64] __attribute__((section(".wram_l"), aligned(4)));
#else
static uint8_t s_bmb_coin_done[64];
#endif
extern sm64ds_actor_kind_t actor_kind_coin __attribute__((weak));

/* func_ov102_0214ae1c + func_ov102_0214baa0: blast, then back home dormant. */
static void bmb_detonate(sm64ds_actor_kind_t* k, uint32_t i, const sm64ds_player_t* pl,
                         sm64ds_actor_hit_t* hit) {
    /* The hit cylinder swells with the body: 0x1c00/0x1000 at the last
     * frame it is sampled. */
    const int32_t grow = k->tm[i] <= 8 ? ONE * 7 / 4 : ONE;
    const int32_t r = sat_fx16_mul(BMB_CYL_R, grow) + BMB_MARIO_R;
    const int32_t h = sat_fx16_mul(BMB_CYL_H, grow);
    const int32_t dx = pl->feet.x - k->pos[i].x, dz = pl->feet.z - k->pos[i].z;
    const int32_t dy = pl->feet.y - k->pos[i].y;
    const int32_t dist = sm64ds_actor_dist_xz(dx, dz);
    if (dist < r && dy < h && dy > -BMB_MARIO_H && !pl->invuln && !pl->dead) {
        sm64ds_actor_push_away(hit, dx, dz, dist);
        hit->damage = 2;                         /* mHurtDamage */
    }
    /* Publish the blast for chain reactions (chomp bomb damage, boss
     * knockback, iron-ball break): consumers add their own cylinder
     * radius, so this is the bomb's swollen radius without Mario's. */
    hit->blast_x = k->pos[i].x;
    hit->blast_y = k->pos[i].y;
    hit->blast_z = k->pos[i].z;
    hit->blast_r = sat_fx16_mul(BMB_CYL_R, grow);
    /* First detonation drops a coin 120 units up (mCoinType: variants
     * 2 and 4 never carry one), into a COIN spawn slot when available. */
    {
        const uint8_t var = k->variant ? k->variant[i] : 0;
        if (var != 2 && var != 4 && i < 64 && !s_bmb_coin_done[i]) {
            s_bmb_coin_done[i] = 1;
            if (&actor_kind_coin) {
                sat_vec3_t cp = k->pos[i];
                cp.y += DSD(120);
                (void)sm64ds_actor_spawn(&actor_kind_coin, &cp, k->yaw_deg[i]);
            }
        }
    }
    k->vz[i] = BMB_DORMANT;
    k->vx[i] = k->vy[i] = 0;
    k->tm[i] = 0;
    if (i < k->count) {                     /* spawned slots have no home */
        k->pos[i] = k->positions[i];
        k->yaw_live[i] = k->yaw_deg[i];
        k->ang[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
    }
    k->st[i] = SM64DS_ACTOR_HIDDEN;
}

void sm64ds_bombhei_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                           const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->live; ++i) {
        if (i >= k->count && k->st[i] == SM64DS_ACTOR_HIDDEN) continue; /* free spawn slot */
        int32_t state = k->vz[i] & 0xff;
        if (state == BMB_DORMANT) {   /* State5: wake once Mario is far enough */
            const int32_t d = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x, mario->y - k->pos[i].y,
                                           mario->z - k->pos[i].z);
            if (d >= BMB_WAKE_DIST) {
                k->vz[i] = 0;
                bmb_walk(k, i);
                k->st[i] = SM64DS_ACTOR_IDLE;
                (void)sm64ds_actor_world_scaled(k, i, ONE);
            }
            continue;
        }
        if (state != BMB_CARRIED &&
            sm64ds_actor_out_of_range(&k->pos[i], mario, ACTOR_UPDATE_RANGE)) continue;

        /* Stomp/punch (the DS kill-by-invincible-char path): a stomp from
         * above bounces the player and detonates the bomb; a punch in the
         * facing arc detonates it directly. Both skip the fuse. */
        if (state != BMB_CARRIED && !pl->dead) {
            const int32_t dx = mario->x - k->pos[i].x;
            const int32_t dz = mario->z - k->pos[i].z;
            const int32_t dy = mario->y - k->pos[i].y;
            const int32_t dist = sm64ds_actor_dist_xz(dx, dz);
            const int stomped = dist < BMB_CYL_R + BMB_MARIO_R &&
                                dy > BMB_CYL_H / 2 && dy < BMB_CYL_H + BMB_MARIO_H &&
                                pl->velocity_y < 0;
            const int punched = pl->punching >= 4 &&
                                dist < BMB_CYL_R + BMB_MARIO_R + 4 * ONE &&
                                dy > -BMB_MARIO_H && dy < BMB_CYL_H &&
                                (int64_t)(k->pos[i].x - mario->x) * pl->punch_dx +
                                (int64_t)(k->pos[i].z - mario->z) * pl->punch_dz > 0;
            if (stomped || punched) {
                if (stomped) hit->bounce = 1;
                bmb_detonate(k, i, pl, hit);
                (void)sm64ds_actor_world_scaled(k, i, ONE);
                continue;
            }
        }

        if (state == BMB_CARRIED) {   /* UpdateCarry: ahead of Mario, in hand */
            const int32_t sn = sat_sin_deg((int32_t)pl->held_yaw * ONE);
            const int32_t cs = sat_cos_deg((int32_t)pl->held_yaw * ONE);
            k->pos[i].x = mario->x + sat_fx16_mul(sn, DSD(40));
            k->pos[i].z = mario->z + sat_fx16_mul(cs, DSD(40));
            k->pos[i].y = mario->y + 6 * ONE;
            k->yaw_live[i] = (int16_t)pl->held_yaw;
            k->ang[i] = (uint16_t)(((int32_t)pl->held_yaw * 65536) / 360);
            /* Behavior's water check also covers carried bombs
             * (mState != 5): a water floor at the bomb detonates it in
             * Mario's hands. The floor must reach the bomb body, so
             * jumps over water do not count. */
            int32_t fh;
            if (sm64ds_floor(col, k->pos[i].x, k->pos[i].z,
                             k->pos[i].y + 2 * ONE, &fh) &&
                fh >= k->pos[i].y - (BMB_CYL_H + 6 * ONE)) {
                const uint16_t attr = sm64ds_last_floor_attribute();
                if (attr < 32u && (col->water_attrs & (1u << attr)))
                    bmb_detonate(k, i, pl, hit);
            }
        } else {
            const uint8_t variant = k->variant[i];
            const int chasing = (k->vz[i] & BMB_CHASE_BIT) != 0;
            uint16_t ang = k->ang[i];
            if (state == BMB_WALKING) {                       /* State0 */
                if (k->turn[i]) --k->turn[i];
                if (variant != 1) {
                    if (!chasing) {
                        k->vx[i] = sm64ds_actor_approach(k->vx[i], BMB_WALK, BMB_WALK_ACC);
                        /* func_ov102_0214b988: notice Mario ahead of it. */
                        const int32_t nd = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x, mario->y - k->pos[i].y,
                                                        mario->z - k->pos[i].z);
                        if (nd <= BMB_NOTICE_DIST &&
                            bmb_angle_diff(sat_atan2_16(mario->x - k->pos[i].x, mario->z - k->pos[i].z), ang)
                                < BMB_NOTICE_ANGLE) {
                            k->vz[i] |= BMB_CHASE_BIT;
                            bmb_light_fuse(k, i, BMB_FUSE_STEPS);
                            k->vx[i] = 0;
                            k->vy[i] = BMB_HOP;
                            k->vz[i] = (k->vz[i] & BMB_CHASE_BIT) | BMB_HOPPING;
                        } else if (variant == 5) {
                            const sat_vec3_t home = k->positions[i];
                            ang = sm64ds_actor_approach_ang(ang, sat_atan2_16(home.x - k->pos[i].x, home.z - k->pos[i].z), BMB_TURN_HOME);
                        } else {
                            const sat_vec3_t home = k->positions[i];
                            if (k->turn[i] == 0 ||
                                sm64ds_actor_dist_xyz(k->pos[i].x - home.x, k->pos[i].y - home.y,
                                             k->pos[i].z - home.z) >= BMB_STRAY) {
                                k->vx[i] = BMB_WALK;
                                bmb_start_turn(k, i, mario);
                            }
                        }
                    } else {
                        k->vx[i] = sm64ds_actor_approach(k->vx[i], BMB_CHASE, BMB_CHASE_ACC);
                        ang = sm64ds_actor_approach_ang(ang, sat_atan2_16(mario->x - k->pos[i].x, mario->z - k->pos[i].z), BMB_TURN_FAST);
                    }
                }
            } else if (state == BMB_TURNING || state == BMB_HOPPING) {   /* State1; State2 turns in the air */
                int grounded_now = 0;
                if (state == BMB_HOPPING) {
                    int32_t h;
                    grounded_now = k->vy[i] <= 0 &&
                        sm64ds_floor(col, k->pos[i].x, k->pos[i].z, k->pos[i].y + 2 * ONE, &h) &&
                        k->pos[i].y <= h + ONE / 16;
                }
                if (state == BMB_HOPPING && grounded_now) {
                    if (!chasing) k->vx[i] = BMB_WALK;
                    bmb_start_turn(k, i, mario);
                } else {
                    ang = sm64ds_actor_approach_ang(ang, k->tgt[i], chasing ? BMB_TURN_FAST : BMB_TURN_SLOW);
                    if (state == BMB_TURNING && ang == k->tgt[i]) bmb_walk(k, i);
                }
            } else if (state == BMB_THROWN) {
                /* handled by the movement below: it ends on ground or wall */
            }
            k->ang[i] = ang;
            k->yaw_live[i] = (int16_t)(((uint32_t)ang * 360u) >> 16);

            /* UpdatePos + UpdateWMClsn: slide along the heading, fall under
             * gravity, stand on the floor, stop at ledges and walls. */
            const int32_t sn = sat_sin_deg((int32_t)ang * 360);
            const int32_t cs = sat_cos_deg((int32_t)ang * 360);
            state = k->vz[i] & 0xff;
            int32_t nx = k->pos[i].x + sat_fx16_mul(sn, k->vx[i]);
            int32_t nz = k->pos[i].z + sat_fx16_mul(cs, k->vx[i]);
            k->vy[i] += BMB_GRAVITY;
            if (k->vy[i] < BMB_TERMINAL) k->vy[i] = BMB_TERMINAL;
            int32_t ny = k->pos[i].y + k->vy[i];
            int32_t h;
            int blocked = 0, on_ground = 0;
            if (k->vx[i] && !(sm64ds_floor(col, nx, nz, k->pos[i].y + BMB_STEP_UP + ONE, &h) &&
                              h - k->pos[i].y < BMB_STEP_UP)) {
                nx = k->pos[i].x; nz = k->pos[i].z;      /* wall or void ahead */
                blocked = 1;
            }
            if (sm64ds_floor(col, nx, nz, ny + BMB_STEP_UP, &h)) {
                if (ny <= h) { ny = h; k->vy[i] = 0; on_ground = 1; }
            } else if (!blocked) {
                nx = k->pos[i].x; nz = k->pos[i].z;
            }
            k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = ny;
            /* Water contact detonates on the spot (CLPS bit 0x20 on the
             * floor just probed, as in Behavior's ground check). */
            if (on_ground) {
                const uint16_t attr = sm64ds_last_floor_attribute();
                if (attr < 32u && (col->water_attrs & (1u << attr))) {
                    bmb_detonate(k, i, pl, hit);
                    (void)sm64ds_actor_world_scaled(k, i, ONE);
                    continue;
                }
            }
            if (state == BMB_WALKING && on_ground && blocked && variant != 1) bmb_start_turn(k, i, mario);
            if (state == BMB_THROWN && (on_ground || blocked)) {   /* State4 */
                bmb_light_fuse(k, i, 8);                          /* 4 frames */
                k->vx[i] = 0;
                k->vz[i] = (k->vz[i] & BMB_CHASE_BIT) | BMB_WALKING;
            }
        }

        /* UpdateFuse: count down, swell over the last four frames, blow at 1. */
        int32_t scale = ONE;
        if (k->tm[i]) {
            --k->tm[i];
            const uint16_t frames = (uint16_t)((k->tm[i] + 1u) >> 1);
            if (frames >= 1 && frames <= 4) scale = ONE + ((int32_t)(5 - frames) * ONE) / 4;
            if (k->tm[i] <= 1) {
                if (state == BMB_CARRIED) {            /* it goes off in Mario's hands */
                    hit->damage = 2;
                    ++hit->count;
                }
                bmb_detonate(k, i, pl, hit);
                (void)sm64ds_actor_world_scaled(k, i, ONE);
                continue;
            }
        }
        (void)sm64ds_actor_world_scaled(k, i, scale);
    }
}

void sm64ds_bombhei_grab(sm64ds_actor_kind_t* k, const sm64ds_player_t* pl, uint8_t grab, uint8_t throw) {
    for (uint32_t i = 0; i < k->count; ++i) {
        const int32_t state = k->vz[i] & 0xff;
        if (state == BMB_CARRIED) {
            if (!throw) continue;
            /* func_ov102_0214bc20: thrown along Mario's facing; lands and blows. */
            k->vz[i] = (k->vz[i] & BMB_CHASE_BIT) | BMB_THROWN;
            k->vx[i] = BMB_THROW_H;
            k->vy[i] = BMB_THROW_V;
            return;
        }
        if (!grab || state > BMB_HOPPING) continue;
        /* func_ov102_0214b3f0: only while the fuse is out or still long. */
        if (k->tm[i] != 0 && k->tm[i] <= 8) continue;
        const int32_t dx = k->pos[i].x - pl->feet.x, dz = k->pos[i].z - pl->feet.z;
        const int32_t dy = k->pos[i].y - pl->feet.y;
        if (sm64ds_actor_dist_xz(dx, dz) < BMB_CYL_R + BMB_MARIO_R + 4 * ONE && dy > -8 * ONE && dy < BMB_MARIO_H) {
            k->vz[i] = (k->vz[i] & BMB_CHASE_BIT) | BMB_CARRIED;   /* bd20 */
            k->vx[i] = k->vy[i] = 0;
            bmb_light_fuse(k, i, BMB_FUSE_STEPS);
            return;
        }
    }
}

/* InitResources: stand at home, facing as placed, walking (variant 1 stands). */
void sm64ds_bombhei_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        k->ang[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->tgt[i] = k->ang[i];
        k->vy[i] = k->vz[i] = 0;
        k->vx[i] = k->variant[i] == 1 ? 0 : BMB_WALK;
        k->turn[i] = BMB_TURN_STEPS;
    }
}
