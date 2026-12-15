#include "actors/behaviors/behaviors.h"
#include "ui/dialogue.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>

/* King Bob-omb (BOMBKING) behavior, ported from the decomp's daBombking_c
 * (d_a_bombking.cpp): INACTIVE -> INTRO (talk substitute) -> ACTIVATE ->
 * CHASE (turn-limited pursuit, arena exit to WALK_HOME, wall/airborne/
 * below-arena falls to RETURN_HOME), front contact GRAB_PLAYER ->
 * CARRY_PLAYER -> THROW_PLAYER, player grab from behind -> HELD_BY_PLAYER
 * -> THROWN (health lost on landing) -> DAMAGED -> GETUP -> CHASE, hill
 * bounce, explosion KNOCKBACK, DEFEATED after the third landing.
 *
 * Saturn adaptations: there is no actor spawning, so THROW_BOMB
 * (which spawns lit Bob-ombs) is not entered; animation lengths stand in
 * for ACTIVATE (160 steps), GETUP (90) and GRAB_PLAYER (60). The
 * intro/home/defeat talks show the extracted DS message (ui/dialogue.c:
 * Mario/star-1 lines 0x96/0x94/0x9a, the DS choices for param1 0 and
 * star 1, our only boss binary) paged by A or a 160-step page timer.
 * The arena
 * point is the placement itself. ApproachAngle keeps the DS decel curve
 * (diff/divisor clamped to the band, maxStep near the target) with steps
 * converted like the Bob-omb port (x0.73 per 60 Hz step, timers x2).
 * The player carry/launch ride hit.player_carried/player_launched into
 * the simulation (player.h grabbed/thrown); the launch hurts for 2.
 * Explosion knockback arrives through hit.blast_* from the Bob-omb port.
 *
 * Storage: ang/tgt are mPrevAngleY/mTargetAngY, vx mHorzSpeed, vy
 * mVertSpeed, tm mStateTimer in steps, vz packs the state (bits 0-4),
 * mActionStep (bits 5-6), intro-talked (bit 7) and throw-launched
 * (bit 8). While GRAB_PLAYER runs, turn holds the player's grab-time
 * feet Y in 1/64 units for the lift interpolation; while a talk state
 * runs it holds the dialogue page instead.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */
#define BK_SPD(ds) ((int32_t)(((ds) * 3) / 4))          /* DS 20.12 speed -> per-step */
#define BK_ACC(ds) ((int32_t)(((ds) * 3) / 8))          /* DS 20.12 accel -> per-step */

enum {
    BK_INACTIVE, BK_INTRO, BK_ACTIVATE, BK_CHASE,
    BK_HELD, BK_THROWN, BK_BOUNCE_HILL, BK_RETURN_HOME,
    BK_DAMAGED, BK_KNOCKBACK, BK_GETUP,
    BK_GRAB_PLAYER, BK_CARRY_PLAYER, BK_THROW_PLAYER,
    BK_WALK_HOME, BK_DEFEATED, BK_THROW_BOMB, BK_HOME_TALK, BK_DEFEAT_TALK
};
/* Bob-omb state packing mirrored from behaviors/bombhei.c. */
#define BK_BMB_THROWN 4
#define BK_BMB_CHASE_BIT 0x100
/* Bob-omb state packing mirrored from behaviors/bombhei.c. */
#define BK_BMB_THROWN 4
#define BK_BMB_CHASE_BIT 0x100
#define BK_STEP_BIT 5
#define BK_INTRO_BIT 7
#define BK_LAUNCHED_BIT 8

#define BK_GRAV BK_ACC(-0x2000)
#define BK_GRAV_HOME BK_ACC(-0x6000)        /* EnterReturnHome vert accel */
#define BK_TERMINAL BK_SPD(-0x3C000)        /* -60.0 */
#define BK_SPEED_CHASE BK_SPD(0x5000)       /* EnterChase 5.0 */
#define BK_SPEED_WALK BK_SPD(0xA000)        /* EnterWalkHome/CarryPlayer 10.0 */
#define BK_THROWN_HORZ BK_SPD(0x14000)      /* EnterThrown 20.0 */
#define BK_THROWN_VERT BK_SPD(0x28000)      /* 40.0 */
#define BK_BOUNCE_HORZ BK_SPD(0x14000)
#define BK_BOUNCE_VERT BK_SPD(0x1E000)      /* 30.0 / 20.0 hop */
#define BK_KNOCK_HORZ BK_SPD(0x5000)
#define BK_KNOCK_VERT BK_SPD(0x28000)
#define BK_KNOCK_HOP_HORZ BK_SPD(0xA000)
#define BK_KNOCK_HOP_VERT BK_SPD(0x1E000)
#define BK_LEAP_HORZ BK_SPD(0x28000)        /* ReturnHome impulse 40.0 */
#define BK_LEAP_VERT BK_SPD(0x2D000)        /* ~45.0 (DS clamps the pitch arc to [30,60]) */
#define BK_PLAYER_LAUNCH_H BK_SPD(0x50000)  /* func_020db54c horz 80.0 */
#define BK_PLAYER_LAUNCH_V BK_SPD(0x28000)  /* vert 40.0 */
#define BK_ARENA_R DSD(1600)                /* 0x640000 arena exit radius */
#define BK_GRAB_R DSD(200)                  /* mdCcAcPos_c2 radius 0xc8000 */
#define BK_MARIO_R (3 * ONE)
#define BK_MARIO_H (12 * ONE)
#define BK_STEP_UP (12 * ONE)
#define BK_TALK_DIST DSD(300)               /* 0x12c000 intro trigger */
#define BK_ACTIVATE_DIST DSD(600)           /* 0x258000 re-activate trigger */
#define BK_HOME_ARRIVE DSD(50)              /* 0x32000 WalkHome arrival */
#define BK_BELOW_ARENA DSD(40)              /* 0x28000 arena-drop tests */
#define BK_ACTIVATE_STEPS 160u              /* start-anim length approx */
#define BK_GETUP_STEPS 90u                  /* getup-anim length approx */
#define BK_GRAB_STEPS 60u                   /* lift-anim length approx */
#define BK_CARRY_STEPS 100u                 /* 0x32 frames x2 */
#define BK_THROW_STEPS 80u                  /* throw-anim length approx */
#define BK_THROW_LAUNCH_AT 40u              /* WillHitFrame 0x14, x2 */
#define BK_DAMAGED_STEPS 100u               /* 0x32 frames x2 */
#define BK_KNOCK_STEPS 400u                 /* 0xc8 frames x2 */
#define BK_PAGE_STEPS 160u                  /* dialogue page timeout */

#if defined(__ELF__)
#define BK_WRAM_L __attribute__((section(".wram_l"), aligned(4)))
#else
#define BK_WRAM_L
#endif
static sat_vec3_t s_boss_death_pos BK_WRAM_L;
static uint8_t s_boss_death_valid BK_WRAM_L;

void sm64ds_actor_boss_record_death(const sat_vec3_t *position) {
    s_boss_death_pos=*position;
    s_boss_death_valid=1u;
}

uint8_t sm64ds_actor_boss_death_position(sat_vec3_t *position) {
    if (!s_boss_death_valid || !position) return 0u;
    *position=s_boss_death_pos;
    return 1u;
}

/* ApproachAngle(cur, target, divisor, band, maxStep) from the decomp's
 * math/Approach.cpp, with per-frame steps converted x0.73 per step. */
static uint16_t bk_approach_angle(uint16_t cur, uint16_t target, int divisor,
                                  int32_t band_ds, int32_t max_ds) {
    const int32_t diff = (int32_t)(int16_t)(target - cur);
    int32_t step_ds;
    uint16_t next;
    if (diff == 0) return cur;
    step_ds = diff / divisor;
    if (step_ds > max_ds || step_ds < -max_ds) {
        if (step_ds > band_ds) step_ds = band_ds;
        else if (step_ds < -band_ds) step_ds = -band_ds;
        return (uint16_t)(cur + (int32_t)(step_ds * 73 / 100));
    }
    next = (uint16_t)(cur + (diff > 0 ? 1 : -1) * (int32_t)(max_ds * 73 / 100));
    if ((int32_t)(int16_t)(target - next) * diff <= 0) return target;
    return next;
}

/* Dialogue paging for the talk states: turn holds the page, tm the
 * page timer. Returns 1 when the last page finished (A or timeout). */
static int bk_talk_advance(sm64ds_actor_kind_t* k, uint32_t i,
                           const sm64ds_player_t* pl, uint16_t msg) {
    const uint8_t pages = sm64ds_dialogue_pages(msg);
    if (pl->talk_advance || (k->tm[i] != 0 && --k->tm[i] == 0)) {
        if (k->turn[i] + 1 < (uint32_t)(pages ? pages : 1)) {
            ++k->turn[i];
            k->tm[i] = BK_PAGE_STEPS;
            return 0;
        }
        return 1;
    }
    return 0;
}

static int32_t bk_state(const sm64ds_actor_kind_t* k, uint32_t i) { return k->vz[i] & 0x1F; }
static int32_t bk_action(const sm64ds_actor_kind_t* k, uint32_t i) { return (k->vz[i] >> BK_STEP_BIT) & 0x3; }
static void bk_set_action(sm64ds_actor_kind_t* k, uint32_t i, int32_t a) {
    k->vz[i] = (k->vz[i] & ~(0x3 << BK_STEP_BIT)) | ((a & 0x3) << BK_STEP_BIT);
}
static uint16_t bk_angle_to(const sm64ds_actor_kind_t* k, uint32_t i, const sat_vec3_t* p) {
    return sat_atan2_16(p->x - k->pos[i].x, p->z - k->pos[i].z);
}
static int32_t bk_angle_diff(uint16_t a, uint16_t b) {
    const int32_t d = (int32_t)(int16_t)(a - b);
    return d < 0 ? -d : d;
}

/* Spawned-bomb tracking (mSpawnedId/mSpawnedThrown/mPhase/mSpawnSlot/
 * mThrowCooldown in the DS). One BOMBKING placement per stage binary,
 * so file-statics suffice. The BOMBHEI kind is linked only where baked;
 * weak so other stage binaries still resolve. */
extern sm64ds_actor_kind_t actor_kind_bombhei __attribute__((weak));
static int16_t s_bk_bombs[2] = {-1, -1};
static uint8_t s_bk_bomb_thrown;
static uint8_t s_bk_phase = 1;
static int8_t s_bk_spawn_slot = -1;
static uint16_t s_bk_cooldown;

static int bk_bomb_empty(int32_t slot) {
    if (slot < 0 || !&actor_kind_bombhei) return 1;
    return actor_kind_bombhei.st[slot] == SM64DS_ACTOR_HIDDEN;
}
/* DetonateSpawnedBombs: arm tracked bombs to go off next step. */
static void bk_detonate_bombs(void) {
    if (!&actor_kind_bombhei) return;
    for (int s = 0; s < 2; ++s) {
        const int32_t slot = s_bk_bombs[s];
        if (slot >= 0 && actor_kind_bombhei.st[slot] != SM64DS_ACTOR_HIDDEN)
            actor_kind_bombhei.tm[slot] = 1;
    }
}
static sat_vec3_t bk_hand_pos(const sm64ds_actor_kind_t* k, uint32_t i) {
    const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
    const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
    sat_vec3_t hp = k->pos[i];
    hp.x += sat_fx16_mul(sn, DSD(40));
    hp.z += sat_fx16_mul(cs, DSD(40));
    hp.y += k->top;
    return hp;
}


static void bk_enter_defeated(sm64ds_actor_kind_t* k, uint32_t i, sm64ds_actor_hit_t* hit) {
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT))) | BK_DEFEATED;
    k->defeated = 1;
    k->st[i] = SM64DS_ACTOR_DEAD;
    if (hit) hit->boss_defeated = 1;
    sm64ds_actor_boss_record_death(&k->pos[i]);
    if (k->unlock) *(uint8_t*)k->unlock = 1;
}
static void bk_enter_thrown(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT))) | BK_THROWN;
    k->vy[i] = BK_THROWN_VERT;
    k->vx[i] = BK_THROWN_HORZ;
    k->st[i] = SM64DS_ACTOR_IDLE;
}
static void bk_enter_chase(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT))) | BK_CHASE;
    k->vx[i] = BK_SPEED_CHASE;
}
static void bk_enter_walk_home(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT))) | BK_WALK_HOME;
    k->vx[i] = BK_SPEED_WALK;
}
static void bk_enter_return_home(sm64ds_actor_kind_t* k, uint32_t i) {
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT) | BK_LAUNCHED_BIT)) | BK_RETURN_HOME;
    k->vx[i] = k->vy[i] = 0;
    k->tm[i] = 60;
    bk_set_action(k, i, 0);
}
static void bk_enter_knockback(sm64ds_actor_kind_t* k, uint32_t i) {
    bk_detonate_bombs();
    if (k->hp_left > 0) --k->hp_left;
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT))) | BK_KNOCKBACK;
    k->vy[i] = BK_KNOCK_VERT;
    k->vx[i] = BK_KNOCK_HORZ;
    k->tgt[i] = bk_angle_to(k, i, &k->positions[i]);
    k->tm[i] = BK_KNOCK_STEPS;
    bk_set_action(k, i, 0);
    k->st[i] = SM64DS_ACTOR_IDLE;
}

/* EnterThrowBomb: spawn into the first empty tracked slot, hold the
 * bomb at the hand, launch it at the throw frame (TickThrowBomb). */
static void bk_enter_throw_bomb(sm64ds_actor_kind_t* k, uint32_t i) {
    s_bk_spawn_slot = -1;
    if (&actor_kind_bombhei) {
        const sat_vec3_t hp = bk_hand_pos(k, i);
        for (int32_t r = 0; r < s_bk_phase; ++r) {
            if (s_bk_bombs[r] >= 0) continue;
            const int idx = sm64ds_actor_spawn(&actor_kind_bombhei, &hp,
                                               (int16_t)k->yaw_live[i]);
            if (idx < 0) continue;
            sm64ds_actor_kind_t* b = &actor_kind_bombhei;
            b->ang[idx] = b->tgt[idx] = k->ang[i];
            b->vx[idx] = b->vy[idx] = 0;
            b->vz[idx] = 0;                 /* BMB_WALKING, fuse unlit */
            b->tm[idx] = 0;
            b->turn[idx] = 0;
            s_bk_bombs[r] = (int16_t)idx;
            s_bk_spawn_slot = (int8_t)r;
            break;
        }
    }
    if (s_bk_spawn_slot < 0) {
        bk_enter_chase(k, i);
        return;
    }
    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT) | (1 << BK_LAUNCHED_BIT))) | BK_THROW_BOMB;
    bk_set_action(k, i, 0);
    k->vx[i] = 0;
    k->tm[i] = 38;                          /* throw frame 0x13, x2 steps */
}

void sm64ds_boss_init(sm64ds_actor_kind_t* k) {
    s_bk_bombs[0] = s_bk_bombs[1] = -1;
    s_bk_bomb_thrown = 0;
    s_bk_spawn_slot = -1;
    s_bk_cooldown = 0;
    s_bk_phase = (uint8_t)((sm64ds_actor_random16() & 1) + 1);   /* mPhase */
    if (k->hp) k->hp_left = k->hp;
    for (uint32_t i = 0; i < k->count; ++i) {
        k->ang[i] = k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->vx[i] = k->vy[i] = 0;
        k->vz[i] = BK_INACTIVE;
        k->tm[i] = 0;
        k->st[i] = SM64DS_ACTOR_IDLE;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

/* Heading slide via the shared helper (actor_math.c); ballistic skips
 * the wall stop (UpdatePosWithOnlySpeed in ReturnHome). */
static void bk_move(sm64ds_actor_kind_t* k, uint32_t i, const sm64ds_collision_t* col,
                    int32_t state, int ballistic, int* grounded_out, int* blocked_out) {
    const int32_t grav = state == BK_RETURN_HOME ? BK_GRAV_HOME : BK_GRAV;
    sm64ds_actor_slide(k, i, col, grav, BK_TERMINAL, BK_STEP_UP, INT32_MIN,
                       ballistic, grounded_out, blocked_out);
}

void sm64ds_actor_behavior_update_boss(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                                       const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    if (k->defeated) return;
    if (k->hp && k->hp_left == 0) k->hp_left = k->hp;
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        const sat_vec3_t home = k->positions[i];
        int32_t state = bk_state(k, i);
        int grounded = 0, blocked = 0;

        /* Explosion knockback (CheckKnockbackHit): checked by most states;
         * during grab/carry/throw it also launches the held player. */
        if (hit->blast_r > 0 && state != BK_HELD && state != BK_THROWN &&
            state != BK_BOUNCE_HILL && state != BK_DAMAGED && state != BK_GETUP &&
            state != BK_KNOCKBACK && state != BK_DEFEATED && state != BK_RETURN_HOME &&
            state != BK_HOME_TALK && state != BK_DEFEAT_TALK) {
            const int32_t dx = k->pos[i].x - hit->blast_x;
            const int32_t dy = k->pos[i].y - hit->blast_y;
            const int32_t dz = k->pos[i].z - hit->blast_z;
            if (sm64ds_actor_dist_xyz(dx, dy, dz) < hit->blast_r + BK_GRAB_R) {
                if ((state == BK_GRAB_PLAYER || state == BK_CARRY_PLAYER ||
                     state == BK_THROW_PLAYER) && !(k->vz[i] & (1 << BK_LAUNCHED_BIT))) {
                    const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
                    const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
                    hit->player_launched = 1;
                    hit->launch_vx = sat_fx16_mul(sn, BK_PLAYER_LAUNCH_H);
                    hit->launch_vy = 0;
                    hit->launch_vz = sat_fx16_mul(cs, BK_PLAYER_LAUNCH_H);
                    hit->count += 1;
                    if (2 > hit->damage) hit->damage = 2;
                    hit->push_x += sn; hit->push_z += cs;
                    k->vz[i] |= (1 << BK_LAUNCHED_BIT);
                }
                bk_enter_knockback(k, i);
                state = BK_KNOCKBACK;
            }
        }

        /* mThrowCooldown decrements in Behavior (skipped while held). */
        if (state != BK_HELD && s_bk_cooldown != 0) --s_bk_cooldown;

        switch (state) {
        case BK_INACTIVE: {
            k->vx[i] = 0;
            k->ang[i] = bk_approach_angle(k->ang[i], k->tgt[i], 1, 0x800, 0x800);
            const int32_t d = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x,
                                                     mario->y - k->pos[i].y,
                                                     mario->z - k->pos[i].z);
            if (!(k->vz[i] & (1 << BK_INTRO_BIT))) {
                if (d < BK_TALK_DIST && !pl->dead) {
                    k->vz[i] = (k->vz[i] & ~0x1F) | BK_INTRO;
                    k->turn[i] = 0;           /* dialogue page */
                    k->tm[i] = BK_PAGE_STEPS;
                }
            } else if (d < BK_ACTIVATE_DIST && mario->y > home.y - DSD(10) && !pl->dead) {
                k->vz[i] = (k->vz[i] & ~0x1F) | BK_ACTIVATE;
                k->tm[i] = BK_ACTIVATE_STEPS;
            }
            break;
        }
        case BK_INTRO: {
            const int32_t d = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x,
                                                     mario->y - k->pos[i].y,
                                                     mario->z - k->pos[i].z);
            hit->player_talk = 1;           /* dialogue lock (TickIntroTalk) */
            hit->talk_msg = 0x96;           /* Mario/star-1 intro line */
            hit->talk_page = (uint8_t)k->turn[i];
            k->vx[i] = 0;
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, mario), 1, 0x800, 0x800);
            if (d > BK_ACTIVATE_DIST) {
                k->vz[i] = (k->vz[i] & ~0x1F) | BK_INACTIVE;
            } else if (bk_talk_advance(k, i, pl, 0x96)) {
                k->vz[i] = (k->vz[i] & ~0x1F) | BK_ACTIVATE | (1 << BK_INTRO_BIT);
                k->tm[i] = BK_ACTIVATE_STEPS;
            }
            break;
        }
        case BK_ACTIVATE:
            k->vx[i] = 0;
            if (k->tm[i] != 0 && --k->tm[i] == 0) bk_enter_chase(k, i);
            break;
        case BK_CHASE: {
            const int32_t d_arena = sm64ds_actor_dist_xyz(mario->x - home.x,
                                                           mario->y - home.y,
                                                           mario->z - home.z);
            if (d_arena > BK_ARENA_R || mario->y < home.y - DSD(10)) {
                bk_enter_walk_home(k, i);
                state = BK_WALK_HOME;
                break;
            }
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, mario), 10, 0x200, 0x100);
            /* ThrowBomb trigger (TickChase tail): cooldown ready, player
             * within 1000 units in the front 45 degrees, slot logic. */
            if (s_bk_cooldown == 0 && &actor_kind_bombhei) {
                int32_t empty = 0;
                for (int32_t s = 0; s < 2; ++s) {
                    if (bk_bomb_empty(s_bk_bombs[s])) {
                        s_bk_bombs[s] = -1;
                        s_bk_bomb_thrown &= (uint8_t)~(1u << s);
                        ++empty;
                    }
                }
                if (empty == 2) s_bk_phase ^= 3;
                if ((s_bk_phase == 2 && s_bk_bombs[1] < 0) ||
                    (s_bk_phase == 1 && empty == 2)) {
                    const int32_t d = sm64ds_actor_dist_xyz(mario->x - k->pos[i].x,
                                                             mario->y - k->pos[i].y,
                                                             mario->z - k->pos[i].z);
                    if (d < DSD(1000) &&
                        bk_angle_diff(bk_angle_to(k, i, mario), k->ang[i]) < 0x2800) {
                        bk_enter_throw_bomb(k, i);
                        state = bk_state(k, i);
                    }
                }
            }
            break;
        }
        case BK_THROW_BOMB: {
            const int32_t slot = s_bk_spawn_slot;
            sm64ds_actor_kind_t* b = &actor_kind_bombhei;
            if (bk_action(k, i) == 0) {
                /* Hold the bomb at the hand until the throw frame. */
                if (b && slot >= 0 && b->st[s_bk_bombs[slot]] != SM64DS_ACTOR_HIDDEN) {
                    b->pos[s_bk_bombs[slot]] = bk_hand_pos(k, i);
                    (void)sm64ds_actor_world_scaled(b, s_bk_bombs[slot], ONE);
                }
                if (k->tm[i] != 0 && --k->tm[i] == 0) {
                    if (b && slot >= 0 &&
                        b->st[s_bk_bombs[slot]] != SM64DS_ACTOR_HIDDEN) {
                        sm64ds_actor_kind_t* bb = b;
                        const int32_t bi = s_bk_bombs[slot];
                        const uint16_t ang = sat_atan2_16(mario->x - bb->pos[bi].x,
                                                           mario->z - bb->pos[bi].z);
                        bb->ang[bi] = bb->tgt[bi] = ang;
                        bb->vx[bi] = BK_SPD(0x14000);
                        bb->vy[bi] = BK_SPD(0x14000);
                        bb->vz[bi] = BK_BMB_THROWN | BK_BMB_CHASE_BIT;
                        bb->tm[bi] = 240;     /* fuse 0x78 frames x2 */
                        s_bk_bomb_thrown |= (uint8_t)(1u << slot);
                    }
                    bk_set_action(k, i, 1);
                    k->tm[i] = 80;
                }
            } else if (k->tm[i] != 0 && --k->tm[i] == 0) {
                s_bk_cooldown = 200;        /* 0x64 frames x2 */
                bk_enter_chase(k, i);
            }
            break;
        }
        case BK_WALK_HOME: {
            const int32_t d_arena = sm64ds_actor_dist_xyz(mario->x - home.x,
                                                           mario->y - home.y,
                                                           mario->z - home.z);
            if (d_arena < BK_ARENA_R && mario->y > home.y - DSD(100)) {
                bk_enter_chase(k, i);
                state = BK_CHASE;
                break;
            }
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, &home), 5, 0x1000, 0x100);
            if (sm64ds_actor_dist_xyz(home.x - k->pos[i].x, home.y - k->pos[i].y,
                                      home.z - k->pos[i].z) < BK_HOME_ARRIVE) {
                k->vz[i] = (k->vz[i] & ~0x1F) | BK_INACTIVE;
                k->tgt[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
                k->vx[i] = 0;
                state = BK_INACTIVE;
            }
            break;
        }
        case BK_HOME_TALK:
        case BK_DEFEAT_TALK: {
            /* Dialogue lock + face the player (TickHomeTalk pauses):
             * 0x94 ring-honor line home, 0x9a defeat line (Mario/star 1). */
            const uint16_t msg = state == BK_HOME_TALK ? 0x94 : 0x9a;
            hit->player_talk = 1;
            hit->talk_msg = msg;
            hit->talk_page = (uint8_t)k->turn[i];
            k->vx[i] = 0;
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, mario), 1, 0x800, 0x800);
            if (bk_talk_advance(k, i, pl, msg)) {
                if (state == BK_HOME_TALK) {
                    bk_enter_chase(k, i);
                } else {
                    bk_enter_defeated(k, i, hit);
                }
            }
            break;
        }
        case BK_DAMAGED:
            k->vx[i] = 0;
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, mario), 1, 0x500, 0x500);
            if (k->tm[i] != 0 && --k->tm[i] == 0) {
                k->vz[i] = (k->vz[i] & ~0x1F) | BK_GETUP;
                k->tm[i] = BK_GETUP_STEPS;
            }
            break;
        case BK_GETUP:
            k->vx[i] = 0;
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, mario), 1, 0x500, 0x500);
            if (k->tm[i] != 0 && --k->tm[i] == 0) bk_enter_chase(k, i);
            break;
        case BK_KNOCKBACK:
            if (k->tm[i] != 0) --k->tm[i];
            k->ang[i] = bk_approach_angle(k->ang[i], k->tgt[i], 5, 0x1000, 0x200);
            break;
        case BK_THROWN:
            break;                          /* ballistic speeds from EnterThrown */
        case BK_BOUNCE_HILL:
            if (k->tm[i] != 0) --k->tm[i];
            break;
        case BK_GRAB_PLAYER: {
            /* Lift player overhead; turn holds grab-time feet Y (1/64 units). */
            if (k->tm[i] != 0) --k->tm[i];
            const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
            const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
            const int32_t prog = BK_GRAB_STEPS - (int32_t)k->tm[i];
            const int32_t start_y = (int32_t)k->turn[i] << 10;
            hit->player_carried = 1;
            hit->carry_pos.x = k->pos[i].x + sat_fx16_mul(sn, DSD(40));
            hit->carry_pos.z = k->pos[i].z + sat_fx16_mul(cs, DSD(40));
            hit->carry_pos.y = start_y + (int32_t)(((int64_t)(k->pos[i].y + k->top - start_y) * prog) / BK_GRAB_STEPS);
            if (k->tm[i] == 0) {
                k->vz[i] = (k->vz[i] & ~0x1F) | BK_CARRY_PLAYER;
                k->vx[i] = BK_SPEED_WALK;
                k->tm[i] = BK_CARRY_STEPS;
                state = BK_CARRY_PLAYER;
            }
            break;
        }
        case BK_CARRY_PLAYER: {
            const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
            const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
            k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, &home), 5, 0x1000, 0x100);
            hit->player_carried = 1;
            hit->carry_pos.x = k->pos[i].x + sat_fx16_mul(sn, DSD(40));
            hit->carry_pos.z = k->pos[i].z + sat_fx16_mul(cs, DSD(40));
            hit->carry_pos.y = k->pos[i].y + k->top;
            if (k->tm[i] != 0 && --k->tm[i] == 0) {
                k->vz[i] = (k->vz[i] & ~(0x1F | (1 << BK_LAUNCHED_BIT))) | BK_THROW_PLAYER;
                k->vx[i] = 0;
                k->tm[i] = BK_THROW_STEPS;
                state = BK_THROW_PLAYER;
            }
            break;
        }
        case BK_THROW_PLAYER:
            k->vx[i] = 0;
            if (k->tm[i] == BK_THROW_LAUNCH_AT && !(k->vz[i] & (1 << BK_LAUNCHED_BIT))) {
                const int32_t sn = sat_sin_deg((int32_t)k->ang[i] * 360);
                const int32_t cs = sat_cos_deg((int32_t)k->ang[i] * 360);
                hit->player_launched = 1;
                hit->launch_vx = sat_fx16_mul(sn, BK_PLAYER_LAUNCH_H);
                hit->launch_vy = BK_PLAYER_LAUNCH_V;
                hit->launch_vz = sat_fx16_mul(cs, BK_PLAYER_LAUNCH_H);
                hit->count += 1;
                if (2 > hit->damage) hit->damage = 2;
                hit->push_x += sn; hit->push_z += cs;
                k->vz[i] |= (1 << BK_LAUNCHED_BIT);
            }
            if (k->tm[i] != 0) --k->tm[i];
            if (k->tm[i] == 0) bk_enter_walk_home(k, i);
            break;
        case BK_RETURN_HOME: {
            const int32_t phase = bk_action(k, i);
            if (phase == 0) {
                k->vx[i] = 0;
                k->ang[i] = bk_approach_angle(k->ang[i], bk_angle_to(k, i, &home), 5, 0x1000, 0x300);
                if (k->tm[i] != 0 && --k->tm[i] == 0) {
                    bk_set_action(k, i, 1);
                    k->ang[i] = bk_angle_to(k, i, &home);
                    k->vx[i] = BK_LEAP_HORZ;
                    k->vy[i] = BK_LEAP_VERT;
                }
            }
            break;
        }
        case BK_HELD: {
            /* Follow the player's hands. Arena exit drops the king into
             * the thrown state (TickHeldByPlayer drop branch). */
            const int32_t sn = sat_sin_deg((int32_t)pl->held_yaw * ONE);
            const int32_t cs = sat_cos_deg((int32_t)pl->held_yaw * ONE);
            k->pos[i].x = mario->x + sat_fx16_mul(sn, DSD(40));
            k->pos[i].z = mario->z + sat_fx16_mul(cs, DSD(40));
            k->pos[i].y = mario->y + k->top;
            k->ang[i] = pl->yaw;
            k->yaw_live[i] = (int16_t)pl->held_yaw;
            k->vy[i] = 0;
            if (sm64ds_actor_dist_xyz(mario->x - home.x, mario->y - home.y,
                                      mario->z - home.z) > BK_ARENA_R ||
                mario->y < home.y - DSD(10)) {
                bk_enter_thrown(k, i);
                state = BK_THROWN;
            }
            break;
        }
        default:
            break;
        }
        state = bk_state(k, i);

        /* Movement (skipped while held: the follow above owns the pose). */
        if (state != BK_HELD) {
            const int ballistic = state == BK_RETURN_HOME && bk_action(k, i) == 1;
            bk_move(k, i, col, state, ballistic, &grounded, &blocked);
        }

        /* Behavior tail: chase/walk-home wall, airborne or below-arena
         * falls convert to the ReturnHome leap (post-move). */
        if ((state == BK_CHASE || state == BK_WALK_HOME) &&
            (blocked || !grounded || k->pos[i].y < home.y - BK_BELOW_ARENA)) {
            bk_enter_return_home(k, i);
            state = BK_RETURN_HOME;
        }

        /* Grounded follow-ups by state. */
        if (grounded) {
            if (state == BK_THROWN) {
                k->vx[i] = 0;
                if (k->pos[i].y < home.y - BK_BELOW_ARENA) {
                    k->vz[i] = (k->vz[i] & ~(0x1F | (0x3 << BK_STEP_BIT))) | BK_BOUNCE_HILL;
                    k->vy[i] = BK_BOUNCE_VERT;
                    k->vx[i] = BK_BOUNCE_HORZ;
                    k->tm[i] = 10;
                    bk_set_action(k, i, 0);
                    state = BK_BOUNCE_HILL;
                } else {
                    if (k->hp_left > 0) --k->hp_left;
                    if (k->hp_left > 0) {
                        k->vz[i] = (k->vz[i] & ~0x1F) | BK_DAMAGED;
                        k->tm[i] = BK_DAMAGED_STEPS;
                        state = BK_DAMAGED;
                    } else {
                        /* Final landing: defeat talk, then defeated. */
                        k->vz[i] = (k->vz[i] & ~0x1F) | BK_DEFEAT_TALK;
                        k->turn[i] = 0;
                        k->tm[i] = BK_PAGE_STEPS;
                        state = BK_DEFEAT_TALK;
                    }
                }
            } else if (state == BK_BOUNCE_HILL) {
                if (bk_action(k, i) == 0) {
                    k->vy[i] = BK_SPD(0x14000);
                    k->vx[i] = BK_SPD(0xA000);
                    k->tm[i] = 10;
                    bk_set_action(k, i, 1);
                } else {
                    bk_enter_return_home(k, i);
                    state = BK_RETURN_HOME;
                }
            } else if (state == BK_KNOCKBACK) {
                if (k->hp_left == 0) {
                    k->vz[i] = (k->vz[i] & ~0x1F) | BK_DEFEAT_TALK;
                    k->turn[i] = 0;
                    k->tm[i] = BK_PAGE_STEPS;
                    state = BK_DEFEAT_TALK;
                } else if (k->tm[i] == 0) {
                    k->vz[i] = (k->vz[i] & ~0x1F) | BK_GETUP;
                    k->tm[i] = BK_GETUP_STEPS;
                    state = BK_GETUP;
                } else {
                    /* Hop back toward the arena (random jitter near it). */
                    if (sm64ds_actor_dist_xyz(k->pos[i].x - home.x, k->pos[i].y - home.y,
                                              k->pos[i].z - home.z) < DSD(600)) {
                        int32_t d = (int32_t)((sm64ds_actor_random16() & 0xF) << 12);
                        if (d > 0x4000) d = 0x4000;
                        k->tgt[i] = (uint16_t)(k->tgt[i] + d);
                    } else {
                        k->tgt[i] = bk_angle_to(k, i, &home);
                    }
                    k->vy[i] = BK_KNOCK_HOP_VERT;
                    k->vx[i] = BK_KNOCK_HOP_HORZ;
                }
            } else if (state == BK_RETURN_HOME && bk_action(k, i) == 1) {
                /* Landed: arena exit walks home; otherwise the home talk
                 * (TickReturnHome's message + HomeTalk), then chase. */
                k->vx[i] = k->vy[i] = 0;
                if (sm64ds_actor_dist_xyz(mario->x - home.x, mario->y - home.y,
                                          mario->z - home.z) > BK_ARENA_R ||
                    mario->y < home.y - DSD(100)) {
                    bk_enter_walk_home(k, i);
                    state = BK_WALK_HOME;
                } else {
                    k->vz[i] = (k->vz[i] & ~0x1F) | BK_HOME_TALK;
                    k->turn[i] = 0;
                    k->tm[i] = BK_PAGE_STEPS;
                    state = BK_HOME_TALK;
                }
            }
        }
        /* Player contact. Stomp bounce is generic (the player bounces off
         * the king's head, no damage either way); front contact in CHASE
         * starts the king grabbing the player (TickChase c2 branch). */
        if (!pl->dead && state != BK_HELD && state != BK_DEFEATED) {
            const int32_t dx = mario->x - k->pos[i].x;
            const int32_t dz = mario->z - k->pos[i].z;
            const int32_t dist_xz = sm64ds_actor_dist_xz(dx, dz);
            const int32_t dy = mario->y - k->pos[i].y;
            if (dist_xz < BK_GRAB_R + BK_MARIO_R) {
                if (dy > k->top - 4 * ONE && dy < k->top + BK_MARIO_H &&
                    pl->velocity_y < 0 &&
                    state != BK_THROWN && state != BK_GRAB_PLAYER &&
                    state != BK_CARRY_PLAYER && state != BK_THROW_PLAYER) {
                    hit->bounce = 1;
                } else if (state == BK_CHASE && !pl->invuln && !pl->grabbed &&
                           dy > -BK_MARIO_H && dy < k->top &&
                           bk_angle_diff(bk_angle_to(k, i, mario), k->ang[i]) <= 0x2800) {
                    k->vz[i] = (k->vz[i] & ~0x1F) | BK_GRAB_PLAYER;
                    k->vx[i] = 0;
                    k->turn[i] = (uint16_t)(mario->y >> 10);   /* lift start (see header) */
                    k->tm[i] = BK_GRAB_STEPS;
                    state = BK_GRAB_PLAYER;
                } else if (state == BK_KNOCKBACK && k->vy[i] < 0 && dy < 0) {
                    hit->bounce = 1;        /* falling king bounces the player */
                }
            }
        }
        if (state == BK_DEFEATED) continue;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

/* Player grab/hold/throw (the grab edge arrives through system_step):
 * from behind in CHASE, or in DAMAGED/GETUP/KNOCKBACK, the player picks
 * the king up (TickChase behind branch / TryGrab); the throw edge then
 * enters THROWN with the DS launch speeds along the player's facing. */
void sm64ds_actor_grab(sm64ds_actor_kind_t* k, const sm64ds_player_t* pl, uint8_t grab, uint8_t throw, sm64ds_actor_hit_t* hit) {
    (void)hit;
    if (k->grab) { k->grab(k, pl, grab, throw); return; }
    if (k->behavior != SM64DS_ACTOR_BOSS || k->defeated) return;
    const sat_vec3_t* feet = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_DEAD) continue;
        const int32_t state = bk_state(k, i);
        if (state == BK_HELD) {
            if (throw) {
                k->ang[i] = pl->yaw;
                bk_enter_thrown(k, i);
                (void)sm64ds_actor_world_scaled(k, i, ONE);
                return;
            }
            continue;
        }
        if (!grab || pl->dead || pl->grabbed) continue;
        const int32_t dx = k->pos[i].x - feet->x, dz = k->pos[i].z - feet->z;
        if (sm64ds_actor_dist_xz(dx, dz) >= BK_GRAB_R + 8 * ONE) continue;
        if (!(feet->y + 8 * ONE > k->pos[i].y && feet->y - 8 * ONE < k->pos[i].y + k->top)) continue;
        int allowed = state == BK_DAMAGED || state == BK_GETUP || state == BK_KNOCKBACK;
        if (state == BK_CHASE) {
            const int32_t to_player = bk_angle_diff(bk_angle_to(k, i, feet), k->ang[i]);
            allowed = to_player > 0x2800;   /* behind the king */
        }
        if (!allowed) continue;
        k->vz[i] = (k->vz[i] & ~0x1F) | BK_HELD;
        k->vx[i] = k->vy[i] = 0;
        k->st[i] = SM64DS_ACTOR_HELD;
        return;
    }
}

uint8_t sm64ds_actor_held(const sm64ds_actor_kind_t* k) {
    if (k->behavior != SM64DS_ACTOR_BOSS) return 0;
    for (uint32_t i = 0; i < k->count; ++i)
        if (bk_state(k, i) == BK_HELD) return 1;
    return 0;
}
