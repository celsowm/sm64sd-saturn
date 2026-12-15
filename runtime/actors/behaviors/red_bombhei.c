#include "actors/behaviors/behaviors.h"

#include <saturn/core.h>
#include <saturn/math2d.h>

/* Bob-omb Buddy (RED_BOMBHEI) behavior, from the decomp's daRedBombhei_c
 * (d_a_red_bombhei.cpp): idle facing the nearest player within 300 units,
 * a talk cylinder (radius/height 140 units) starts the talk, and cannon
 * variants (spawn X-angle low byte 1 = pan, 2 = cut) run the
 * cannon-opening cutscene instead of a plain message when their linked
 * shutter is still closed. Variant 3 is the red-coin tutor; anything
 * else is a generic message buddy.
 *
 * Saturn adaptations: there is no dialogue text, message paging, or
 * camera cutscene, so talks are input-locked pauses (player_talk through
 * the hit struct) with the DS turn rates: generic/red-coin 150 steps,
 * cannon-closed pre-talk 60, message-in-cutscene 90, shutter wait while
 * the lid rises, closing message 60. The shutter find mirrors
 * EnterCannonOpening (linked = param low byte 1, still closed), picking
 * the nearest such shutter; its opening is the cannon_shutter.c module.
 * Character-specific buddies (param 0xB27/0xB28) never spawn for Mario,
 * as in InitResources.
 *
 * Per-placement state: ang is mAngleY, tgt the full spawn param, tm the
 * state timer in steps, vz packs the state (bits 0-1), the cutscene
 * phase (bits 2-3) and mCannonOpened (bit 4). The baked variant byte is
 * the spawn X-angle low byte (see level.py placements). Conversions
 * follow behaviors/bombhei.c.
 */
#define ONE SAT_FX16_ONE
#define DSD(u) ((int32_t)((u) * 4194))                  /* DS units -> 16.16 */

enum { RB_IDLE, RB_TALK, RB_CANNON };
#define RB_OPENED_BIT 0x10
#define RB_FACE_DIST DSD(300)               /* HorzDist gate in Behavior */
#define RB_TALK_R DSD(140)                  /* mdCcAc_c cylinder 0x8c000 */
#define RB_MARIO_R (3 * ONE)
#define RB_MARIO_H (12 * ONE)
#define RB_TURN_FACE 0xBB                   /* DS 0x100 x0.73 per step */
#define RB_TURN_TALK 0x5D7                  /* DS 0x800 x0.73 per step */
#define RB_TALK_STEPS 150u
#define RB_CANNON_PRE_STEPS 60u
#define RB_CANNON_MSG_STEPS 90u
#define RB_CANNON_PAN_STEPS 30u
#define RB_CANNON_POST_STEPS 60u
#define ACTOR_UPDATE_RANGE (200 * ONE)

/* Linked cannon shutter kind (baked where cannons exist); weak so other
 * stage binaries linking this file keep resolving. */
extern sm64ds_actor_kind_t actor_kind_cannon_shutter __attribute__((weak));

static int rb_shutter_index(const sm64ds_actor_kind_t* k, uint32_t i) {
    if (!&actor_kind_cannon_shutter) return -1;
    const sm64ds_actor_kind_t* s = &actor_kind_cannon_shutter;
    int32_t best = -1;
    int32_t best_d = 0;
    for (uint32_t j = 0; j < s->count; ++j) {
        if (!s->variant || s->variant[j] != 1) continue;    /* linked only */
        if ((s->vz[j] & 0xFF) == 2) continue;               /* already open */
        const int32_t d = sm64ds_actor_dist_xz(s->pos[j].x - k->pos[i].x,
                                               s->pos[j].z - k->pos[i].z);
        if (best < 0 || d < best_d) { best = (int32_t)j; best_d = d; }
    }
    return best;
}

void sm64ds_red_bombhei_init(sm64ds_actor_kind_t* k) {
    for (uint32_t i = 0; i < k->count; ++i) {
        k->tgt[i] = k->turn[i];             /* bake-time param carrier */
        k->turn[i] = 0;
        k->ang[i] = (uint16_t)(((int32_t)k->yaw_deg[i] * 65536) / 360);
        k->yaw_live[i] = k->yaw_deg[i];
        k->tm[i] = 0;
        /* Luigi/Wario-only placements never spawn for Mario. */
        k->st[i] = (k->tgt[i] == 0xB27 || k->tgt[i] == 0xB28)
                       ? SM64DS_ACTOR_HIDDEN : SM64DS_ACTOR_IDLE;
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}

void sm64ds_red_bombhei_update(sm64ds_actor_kind_t* k, const sm64ds_collision_t* col,
                               const sm64ds_player_t* pl, sm64ds_actor_hit_t* hit) {
    (void)col;
    const sat_vec3_t* mario = &pl->feet;
    for (uint32_t i = 0; i < k->count; ++i) {
        if (k->st[i] == SM64DS_ACTOR_HIDDEN) continue;   /* character-specific */
        if (sm64ds_actor_out_of_range(&k->pos[i], mario, ACTOR_UPDATE_RANGE) &&
            (k->vz[i] & 3) == RB_IDLE)
            continue;
        const int32_t state = k->vz[i] & 3;
        const uint8_t variant = k->variant ? k->variant[i] : 0;
        const int32_t dx = mario->x - k->pos[i].x;
        const int32_t dz = mario->z - k->pos[i].z;

        if (state == RB_IDLE) {
            if (!pl->dead && sm64ds_actor_dist_xz(dx, dz) < RB_FACE_DIST)
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], sat_atan2_16(dx, dz),
                                                      RB_TURN_FACE);
            /* Talk cylinder touch (UpdateIdle). */
            if (!pl->dead && !pl->grabbed && !pl->thrown && !pl->talking &&
                sm64ds_actor_dist_xz(dx, dz) < RB_TALK_R + RB_MARIO_R &&
                mario->y < k->pos[i].y + RB_TALK_R &&
                mario->y + RB_MARIO_H > k->pos[i].y - RB_TALK_R) {
                const int cannon_role = variant == 1 || variant == 2;
                const int shutter = cannon_role ? rb_shutter_index(k, i) : -1;
                /* bit5: cannon opening pending after this talk */
                k->vz[i] = (k->vz[i] & ~0x2Fu) | RB_TALK |
                           (shutter >= 0 ? (1u << 5) : 0);
                /* stash the shutter index in the high param bits' place:
                 * tgt keeps the low 15 param bits plus a cannon flag. */
                k->tm[i] = cannon_role && shutter >= 0 ? RB_CANNON_PRE_STEPS
                                                       : RB_TALK_STEPS;
            }
        } else if (state == RB_TALK) {
            hit->player_talk = 1;
            if (!pl->dead)
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], sat_atan2_16(dx, dz),
                                                      RB_TURN_TALK);
            if (k->tm[i] != 0 && --k->tm[i] == 0) {
                if (k->vz[i] & (1u << 5)) {
                    k->vz[i] = (k->vz[i] & ~0x17u) | RB_CANNON;
                    k->tm[i] = RB_CANNON_MSG_STEPS;
                } else {
                    k->vz[i] &= ~3u;
                }
            }
        } else { /* RB_CANNON: opening cutscene phases */
            hit->player_talk = 1;
            const int32_t phase = (k->vz[i] >> 2) & 3;
            sm64ds_actor_kind_t* s = &actor_kind_cannon_shutter;
            const int32_t shutter = rb_shutter_index(k, i);
            if (phase == 0) {
                if (!pl->dead)
                    k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], sat_atan2_16(dx, dz),
                                                          RB_TURN_TALK);
                if (k->tm[i] != 0 && --k->tm[i] == 0) {
                    k->vz[i] = (k->vz[i] & ~0xCu) | (1u << 2);   /* phase 1 */
                    k->tm[i] = RB_CANNON_PAN_STEPS;
                }
            } else if (phase == 1) {
                if (shutter >= 0 && !pl->dead)
                    k->ang[i] = sm64ds_actor_approach_ang(
                        k->ang[i],
                        sat_atan2_16(s->pos[shutter].x - k->pos[i].x,
                                     s->pos[shutter].z - k->pos[i].z),
                        RB_TURN_TALK);
                if (k->tm[i] != 0 && --k->tm[i] == 0) {
                    if (shutter >= 0) s->vz[shutter] = 1;        /* StartOpening */
                    k->vz[i] = (k->vz[i] & ~0xCu) | (2u << 2);   /* phase 2 */
                }
            } else if (phase == 2) {
                if (shutter < 0 || (s->vz[shutter] & 0xFF) == 2) {
                    k->vz[i] = (k->vz[i] & ~0xCu) | (3u << 2);   /* phase 3 */
                    k->tm[i] = RB_CANNON_POST_STEPS;
                }
            } else {
                if (k->tm[i] != 0 && --k->tm[i] == 0) {
                    k->vz[i] = (k->vz[i] & ~0x3Fu) | RB_OPENED_BIT;  /* idle, opened */
                }
            }
        }
        k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
