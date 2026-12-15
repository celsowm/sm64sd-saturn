#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* Goomba behavior. Linked only into stages that bake a KURIBO kind; the
 * generated actor_kuribo.c plugs the entry points into its kind.
 *
 * Ported from the decomp's daKrb_c (d_a_krb.cpp), capless branch only: the
 * Saturn runtime has no enemy caps, Yoshi, or Goomba King, so the capped
 * flee paths, STATE_TUMBLE (cap release / Yoshi throw), STATE_PAUSE and the
 * king-minion follower are not entered. STATE_WALK wander/chase, STATE_JUMP
 * (BeginJump), STATE_ATTACKED_MARIO, the ledge check, the stuck/unstick
 * checks, the far-player deactivation and the player contact rules follow
 * the decomp.
 *
 * The per-type tables are ROM data (overlay 84 in this ROM; the decomp's
 * ov084 addresses are from another revision). Type is by actor id:
 * 0 KURIBO_S, 1 KURIBO, 2 KURIBO_L, 3 king minion. Only actor 200 (NORMAL)
 * placements are baked for any enabled stage, so KRB_TYPE is fixed at
 * NORMAL until the bake carries the type.
 *
 * Units follow the Bob-omb port (behaviors/bombhei.c):
 *   - a distance in DS units is x 0.064 (DSD);
 *   - a DS 20.12 speed is 3/4 of itself in 16.16 per 60 Hz step, an
 *     acceleration 3/8 (the DS game logic runs one frame per two steps);
 *   - a DS frame count doubles; a per-frame angle step halves and carries
 *     the 1.46 factor that keeps the DS turning radius.
 * Angles are DS 0x10000-per-turn. Per-placement state packs into the shared
 * arrays the way bombhei.c does: ang is mPrevAngleY (the smoothed heading
 * movement follows), tgt is mTargetAngleY, turn is mHeadingHoldTimer in
 * steps, tm is mStuckTimer in steps (or the respawn countdown while DEAD),
 * vx is mHorzSpeed, vy is mVertSpeed, and vz packs the state (bits 0-3),
 * MOVE_AVOIDING (bit 4), mTargetHorzSpeed==run (bit 5) and mUnstickTimer in
 * steps (bits 8-17). mInitAngleY is a pure function of the positions, so the
 * target picker recomputes it each step instead of storing it.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define KRB_SPD(ds) ((int32_t)(((ds) * 3) / 4))         /* DS 20.12 speed -> per-step 16.16 */
#define KRB_ACC(ds) ((int32_t)(((ds) * 3) / 8))         /* DS 20.12 accel -> per-step 16.16 */

enum { KRB_SMALL, KRB_NORMAL, KRB_LARGE, KRB_MINION };
#define KRB_TYPE KRB_NORMAL

/* Per-type ROM tables (DS 20.12 unless noted), indexed by GoombaType.
 * KRB_TYPE is a compile-time constant today, so these fold to immediates;
 * keep them out of .wram_l (NOLOAD: initialized contents would be zeroed
 * at startup if they were ever materialized). The stuck sample below is
 * zero-initialized and belongs in Low WRAM. */
#if defined(__ELF__)
#define KRB_WRAM_L __attribute__((section(".wram_l"), aligned(4)))
#else
#define KRB_WRAM_L
#endif
static const int32_t s_krb_walk_ds[4] = {0x0AAA, 0x2000, 0x4AAA, 0x6000};
static const int32_t s_krb_run_ds[4] = {0xA800, 0x15000, 0x15000, 0x15000};
static const int32_t s_krb_jumpv_ds[4] = {0x8000, 0x10000, 0x20000, 0x10000};
static const int32_t s_krb_vaccel_ds[4] = {-0x0AAA, -0x2000, -0x4AAA, -0x2000};
static const int32_t s_krb_cylh_ds[4] = {40, 100, 224, 100};   /* DS units */
static const uint8_t s_krb_damage[4] = {0, 1, 2, 1};

#define KRB_WALK KRB_SPD(s_krb_walk_ds[KRB_TYPE])
#define KRB_RUN KRB_SPD(s_krb_run_ds[KRB_TYPE])
#define KRB_JUMP_V KRB_SPD(s_krb_jumpv_ds[KRB_TYPE])
#define KRB_GRAV KRB_ACC(s_krb_vaccel_ds[KRB_TYPE])
#define KRB_TERMINAL KRB_SPD(-0x32000)        /* -50.0 DS units, InitResources */
#define KRB_CYL_R DSD(60)                     /* 60 x scale; NORMAL scale is 1.0 */
#define KRB_CYL_H DSD(s_krb_cylh_ds[KRB_TYPE])
#define KRB_SPEED_ACC KRB_ACC(0x500)          /* func_ov084_0212abd4 approach step */
#define KRB_CHASE_R DSD(500)                  /* func_ov084_021290d4 */
#define KRB_HOME_R DSD(1000)                  /* func_ov084_02129cf4 distThresh */
#define KRB_FAR_R DSD(1500)                   /* Behavior IsTooFarAwayFromPlayer */
#define KRB_MARIO_R (3 * ONE)                 /* the player's collision radius */
#define KRB_MARIO_H (12 * ONE)                /* the player's body height */
#define KRB_STEP_UP (6 * ONE)                 /* tallest ledge it walks onto */
#define KRB_CLIFF_REACH DSD(50)               /* IsGoingOffCliff reach */
#define KRB_STUCK_WINDOW DSD(10)              /* Behavior stuck check */
#define KRB_RESPAWN_STEPS 300u                /* Saturn precedent (chaser); the DS death anim length is not tabulated here */
#define KRB_HEADING_HOLD 50u                  /* 25 DS frames, x2 steps */
#define KRB_WANDER_HOLD 200u                  /* 100 DS frames, x2 steps */

/* Turn steps per 60 Hz step (DS per-frame step x 0.73, see bombhei.c). */
#define KRB_TURN_WALK 0x175                   /* DS 0x200 */
#define KRB_TURN_HOME 0x2EA                   /* DS 0x400 (unstick/home) */
#define KRB_TURN_JUMP 0x5D5                   /* DS 0x800 (ActJump) */

enum { KRB_ST_WALK, KRB_ST_ATTACKED_MARIO, KRB_ST_JUMP };
#define KRB_AVOIDING 0x10
#define KRB_TARGET_RUN 0x20

/* Behavior's stuck-check sample (mStuckCheckPos). One KURIBO kind is baked
 * per stage binary, so a file-local sample indexed by placement is enough;
 * placements past the table skip the stuck check. Kept in Low WRAM (like
 * the boss death spot in boss.c): BoB's High WRAM margin is thin. */
#define KRB_MAX_STUCK 32
static sat_vec3_t s_krb_stuck_pos[KRB_MAX_STUCK] KRB_WRAM_L;

/* Approach/dist/RNG helpers are shared: see behaviors/actor_math.c. The DS
 * wander uses RandomIntInternal; the shared LCG is not the DS sequence. */

static int32_t krb_unstick(const sm64ds_actor_kind_t* k, uint32_t i) {
    return (k->vz[i] >> 8) & 0x3FF;
}
static void krb_set_unstick(sm64ds_actor_kind_t* k, uint32_t i, int32_t steps) {
    k->vz[i] = (k->vz[i] & ~0x3FF00) | ((steps & 0x3FF) << 8);
}

/* Back to the spawn heading at home, walking (InitResources seeding). */
static void krb_reset_home(sm64ds_actor_kind_t* k, uint32_t i) {
    k->pos[i] = k->positions[i];
    k->ang[i] = k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
    k->yaw_live[i] = k->yaw_deg[i];
    k->vx[i] = KRB_WALK;
    k->vy[i] = 0;
    k->vz[i] = KRB_ST_WALK;                    /* target speed walk, no timers */
    k->turn[i] = 0;
    k->tm[i] = 0;
    k->st[i] = SM64DS_ACTOR_IDLE;
    if (i < KRB_MAX_STUCK) s_krb_stuck_pos[i] = k->positions[i];
    (void)sm64ds_actor_world_scaled(k, i, ONE);
}

/* BeginJump (func_ov084_02129c9c): hop in place; STATE_JUMP comes back to
 * STATE_WALK on landing (ActJump). */
static void krb_begin_jump(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & ~0xF) | KRB_ST_JUMP;
    k->vx[i] = 0;
    k->vy[i] = KRB_JUMP_V;
}

void sm64ds_kuribo_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) krb_reset_home(k, i);
}

void sm64ds_kuribo_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                          const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    const sat_vec3_t* mario = &pl->feet;
    const int32_t contact_r = KRB_CYL_R + KRB_MARIO_R;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) {
            if (--k->tm[i] == 0) krb_reset_home(k, i);
            continue;
        }
        const sat_vec3_t home = k->positions[i];
        int32_t state = k->vz[i] & 0xF;

        /* func_ov084_021290d4 upkeep: unstick counts down (cleared outright
         * in STATE_ATTACKED_MARIO); otherwise the chase radius is 500 DS
         * units, shrinking 20 units per stuck frame past 10 (in steps:
         * past 20, by DSD(10) a step) to a 10-unit floor. */
        int32_t chase_r = KRB_CHASE_R;
        if (krb_unstick(k, i) != 0) {
            krb_set_unstick(k, i, state == KRB_ST_ATTACKED_MARIO ? 0
                                 : krb_unstick(k, i) - 1);
        } else if ((int32_t)k->tm[i] > 20) {
            chase_r = KRB_CHASE_R - (int32_t)(k->tm[i] - 20) * DSD(10);
            if (chase_r < DSD(10)) chase_r = DSD(10);
        }

        /* Behavior: too far from the player (1500 DS units) deactivates the
         * Goomba back at its home spot. The axis pre-check keeps the
         * shifted-square distance below from overflowing at map ranges. */
        /* (Unsigned range trick per axis: |a-b| > R <=> (a-b+R) > 2R.) */
        if ((uint32_t)(mario->x - k->pos[i].x + KRB_FAR_R) > (uint32_t)(2 * KRB_FAR_R) ||
            (uint32_t)(mario->y - k->pos[i].y + KRB_FAR_R) > (uint32_t)(2 * KRB_FAR_R) ||
            (uint32_t)(mario->z - k->pos[i].z + KRB_FAR_R) > (uint32_t)(2 * KRB_FAR_R) ||
            sm64ds_actor_dist_xyz(mario->x - k->pos[i].x, mario->y - k->pos[i].y,
                         mario->z - k->pos[i].z) > KRB_FAR_R) {
            krb_reset_home(k, i);
            continue;
        }

        /* func_ov084_02129cf4 target pick, capless branch: head home when
         * strayed past 1000 units from it, ignore a player farther than
         * that from home, otherwise chase the player. */
        uint16_t init_ang;
        int32_t dist_to_player = -1;          /* -1: the 25000.0 sentinel */
        if (sm64ds_actor_dist_xyz(k->pos[i].x - home.x, k->pos[i].y - home.y,
                         k->pos[i].z - home.z) > KRB_HOME_R) {
            init_ang = sat_atan2_16(home.x - k->pos[i].x, home.z - k->pos[i].z);
        } else if (sm64ds_actor_dist_xyz(mario->x - home.x, mario->y - home.y,
                                mario->z - home.z) > KRB_HOME_R) {
            init_ang = k->ang[i];
        } else {
            dist_to_player = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x,
                                          mario->y - k->pos[i].y,
                                          mario->z - k->pos[i].z);
            init_ang = sat_atan2_16(mario->x - k->pos[i].x, mario->z - k->pos[i].z);
        }

        /* func_ov084_02129ed4 player contact, capless. JumpedOnByPlayer is
         * tested in every state; the hurt below only lands in STATE_WALK. */
        const int32_t dx = mario->x - k->pos[i].x, dz = mario->z - k->pos[i].z;
        const int32_t dy = mario->y - k->pos[i].y;
        const int32_t dist_xz = sm64ds_actor_dist_xz(dx, dz);
        /* Punch (HIT_PUNCH): death in any state, no bounce. */
        if (!pl->dead && pl->punching >= 4 &&
            dist_xz < contact_r + 4 * ONE && dy > -KRB_MARIO_H && dy < KRB_CYL_H &&
            (int64_t)(k->pos[i].x - mario->x) * pl->punch_dx +
            (int64_t)(k->pos[i].z - mario->z) * pl->punch_dz > 0) {
            k->st[i] = SM64DS_ACTOR_DEAD;       /* DEATH_PUNCHED */
            k->tm[i] = KRB_RESPAWN_STEPS;
            (void)sm64ds_actor_world_scaled(k, i, ONE);
            continue;
        }
        if (!pl->dead && dist_xz < contact_r && dy > 0 && dy < KRB_MARIO_H &&
            pl->velocity_y < 0) {
            hit->bounce = 1;                    /* Bounce(40.0) */
            k->st[i] = SM64DS_ACTOR_DEAD;       /* DEATH_STOMPED */
            k->tm[i] = KRB_RESPAWN_STEPS;
            (void)sm64ds_actor_world_scaled(k, i, ONE);
            continue;
        }
        if (!pl->dead && !pl->invuln && state == KRB_ST_WALK &&
            dist_xz < contact_r && dy < KRB_CYL_H && dy > -KRB_MARIO_H) {
            /* Hurt(origin, damage[type], knockback 12.0): push along the
             * contact normal with the per-type damage, then hop away
             * (STATE_ATTACKED_MARIO). SMALL (damage 0) dies instead. */
            ++hit->count;
            if (dist_xz > 0) {
                hit->push_x += (int32_t)(((int64_t)dx * ONE) / dist_xz);
                hit->push_z += (int32_t)(((int64_t)dz * ONE) / dist_xz);
            }
            if (s_krb_damage[KRB_TYPE] > hit->damage)
                hit->damage = s_krb_damage[KRB_TYPE];
            if (KRB_TYPE == KRB_SMALL) {
                k->st[i] = SM64DS_ACTOR_DEAD;
                k->tm[i] = KRB_RESPAWN_STEPS;
                continue;
            }
            k->vz[i] = (k->vz[i] & ~0xF) | KRB_ST_ATTACKED_MARIO;
            state = KRB_ST_ATTACKED_MARIO;
        }

        /* State handler. */
        int32_t step = KRB_TURN_WALK;
        if (state == KRB_ST_JUMP) {             /* ActJump */
            int32_t h;
            const int grounded = k->vy[i] <= 0 &&
                sm64ds_floor(col, k->pos[i].x, k->pos[i].z, k->pos[i].y + ONE, &h) &&
                k->pos[i].y <= h + ONE / 16;
            if (grounded) {
                k->vz[i] = (k->vz[i] & ~0xF) | KRB_ST_WALK;
            } else {
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], k->tgt[i], KRB_TURN_JUMP);
            }
        } else if (state == KRB_ST_ATTACKED_MARIO) {   /* ActAttackedMario */
            krb_begin_jump(k, i);
            k->tgt[i] = init_ang;
            k->vz[i] &= ~KRB_AVOIDING;
        } else {                                /* ActWalk, ordinary Goomba */
            const int32_t target_speed = (k->vz[i] & KRB_TARGET_RUN) ? KRB_RUN : KRB_WALK;
            k->vx[i] = sm64ds_actor_approach(k->vx[i], target_speed, KRB_SPEED_ACC);

            if (k->vz[i] & KRB_AVOIDING) {
                /* Turn toward the away heading until it is reached; speed
                 * handling is skipped this step, as in the decomp. */
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], k->tgt[i], KRB_TURN_WALK);
                if (k->ang[i] == k->tgt[i]) k->vz[i] &= ~KRB_AVOIDING;
            } else if (krb_unstick(k, i) != 0) {
                /* Unstick (capless): walk speed home at the fast turn. */
                k->vz[i] &= ~KRB_TARGET_RUN;
                k->tgt[i] = sat_atan2_16(home.x - k->pos[i].x, home.z - k->pos[i].z);
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], k->tgt[i], KRB_TURN_HOME);
            } else {
                if (dist_to_player < 0) {
                    k->tgt[i] = init_ang;
                    k->turn[i] = KRB_HEADING_HOLD;
                }
                /* AngleAwayFromWallOrCliff: no floor within the 50-unit
                 * reach along the target heading turns it around. The
                 * movement probe below catches walls at the next position
                 * the same way. */
                {
                    const int32_t sn = sat_sin_deg((int32_t)k->tgt[i] * 360);
                    const int32_t cs = sat_cos_deg((int32_t)k->tgt[i] * 360);
                    const int32_t px = k->pos[i].x + sat_fx16_mul(sn, KRB_CLIFF_REACH);
                    const int32_t pz = k->pos[i].z + sat_fx16_mul(cs, KRB_CLIFF_REACH);
                    int32_t h;
                    if (!sm64ds_floor(col, px, pz, k->pos[i].y + KRB_STEP_UP, &h) ||
                        k->pos[i].y - h > 24 * ONE) {
                        k->vz[i] |= KRB_AVOIDING;
                        k->tgt[i] = (uint16_t)(k->ang[i] + 0x8000);
                    }
                }
                if (!(k->vz[i] & KRB_AVOIDING)) {
                    if (dist_to_player >= 0 && dist_to_player < chase_r) {
                        /* Chase: hop first when at walk target, then run. */
                        if (!(k->vz[i] & KRB_TARGET_RUN)) krb_begin_jump(k, i);
                        k->vz[i] |= KRB_TARGET_RUN;
                        k->tgt[i] = init_ang;
                    } else {
                        k->vz[i] &= ~KRB_TARGET_RUN;
                        if (k->turn[i] != 0) {
                            --k->turn[i];
                        } else if (sm64ds_actor_random16() & 3) {
                            k->tgt[i] = (uint16_t)(k->ang[i] + (int16_t)sm64ds_actor_random16());
                            k->turn[i] = KRB_WANDER_HOLD;
                        } else {
                            k->tgt[i] = sm64ds_actor_random16();
                            krb_begin_jump(k, i);
                        }
                    }
                }
                if ((int32_t)k->tm[i] > 60)    /* stuck more than 30 frames */
                    krb_set_unstick(k, i, (int32_t)k->tm[i]);
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], k->tgt[i], step);
            }
        }

        /* UpdatePos: slide along the heading, gravity in STATE_JUMP, stand
         * on the floor, stop at walls and ledges (the cliff check keeps a
         * walking Goomba from stepping off; a hop may cross). */
        {
            const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
            const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
            const int32_t cur_state = k->vz[i] & 0xF;
            int32_t nx = k->pos[i].x + sat_fx16_mul(sn, k->vx[i]);
            int32_t nz = k->pos[i].z + sat_fx16_mul(cs, k->vx[i]);
            int32_t ny = k->pos[i].y;
            int blocked = 0;
            int32_t wh;
            if (k->vx[i] && !(sm64ds_floor(col, nx, nz, k->pos[i].y + KRB_STEP_UP + ONE, &wh) &&
                              wh - k->pos[i].y < KRB_STEP_UP)) {
                nx = k->pos[i].x; nz = k->pos[i].z;
                blocked = 1;
            }
            if (cur_state == KRB_ST_JUMP) {
                int32_t h;
                k->vy[i] += KRB_GRAV;
                if (k->vy[i] < KRB_TERMINAL) k->vy[i] = KRB_TERMINAL;
                ny = k->pos[i].y + k->vy[i];
                if (sm64ds_floor(col, nx, nz, ny + KRB_STEP_UP, &h)) {
                    if (ny <= h) { ny = h; k->vy[i] = 0; }
                } else if (!blocked) {
                    nx = k->pos[i].x; nz = k->pos[i].z;
                }
            } else {
                int32_t h;
                if (!blocked && sm64ds_floor(col, nx, nz, k->pos[i].y + 8 * ONE, &h) &&
                    h - k->pos[i].y < KRB_STEP_UP && k->pos[i].y - h < 24 * ONE) {
                    ny = h;
                } else if (!blocked) {
                    blocked = 1;                /* floor fell away: stay */
                    nx = k->pos[i].x; nz = k->pos[i].z;
                }
            }
            k->pos[i].x = nx; k->pos[i].z = nz; k->pos[i].y = ny;
            if (blocked && cur_state == KRB_ST_WALK && !(k->vz[i] & KRB_AVOIDING)) {
                k->vz[i] |= KRB_AVOIDING;
                k->tgt[i] = (uint16_t)(k->ang[i] + 0x8000);
            }
            k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        }

        /* Behavior stuck check, STATE_WALK only: barely moved from the
         * sample point builds mStuckTimer; 300 stuck frames with no
         * unstick running sends it home (the DS also spawns a coin). */
        if (i < KRB_MAX_STUCK) {
            if ((k->vz[i] & 0xF) == KRB_ST_WALK) {
                const sat_vec3_t* sp = &s_krb_stuck_pos[i];
                if (sm64ds_actor_dist_xz(k->pos[i].x - sp->x, k->pos[i].z - sp->z) < KRB_STUCK_WINDOW) {
                    if (++k->tm[i] >= 600 && krb_unstick(k, i) == 0) {
                        krb_reset_home(k, i);
                        continue;
                    }
                } else {
                    k->tm[i] = 0;
                    s_krb_stuck_pos[i] = k->pos[i];
                }
            } else if (krb_unstick(k, i) == 0) {
                k->tm[i] = 0;
            }
        }
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
