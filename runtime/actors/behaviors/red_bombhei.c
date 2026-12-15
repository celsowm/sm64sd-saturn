#include "actors/behaviors/behaviors.h"
#include "ui/dialogue.h"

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
 * Saturn adaptations: there is no camera cutscene, so talks are
 * input-locked pauses (player_talk through the hit struct) showing the
 * extracted DS message (ui/dialogue.c) one page at a time: A advances a
 * page and a 160-step page timer does the same, so no-input runs still
 * finish. Generic messages come from ObjectMessageIDToActualMessageID
 * (the interleaved threshold/base pair table extracted from the
 * decompressed ARM9 binary) plus Mario's character offset 0; cannon
 * pre/post messages are remap(param) and remap(param)+1 (2003->0x8f/
 * 0x90 in BoB, 2850->0x14a/0x14b elsewhere, as in the DS sublevel
 * branch). The red-coin tutor's first-talk flag is a file static reset
 * at init (the port has no red-coin counter, so later talks use the
 * <=3-coins line; the touch-screen map arrows are omitted). The shutter
 * find mirrors
 * EnterCannonOpening (linked = param low byte 1, still closed), picking
 * the nearest such shutter; its opening is the cannon_shutter.c module.
 * Character-specific buddies (param 0xB27/0xB28) never spawn for Mario,
 * as in InitResources.
 *
 * Per-placement state: ang is mAngleY, tgt the full spawn param, tm the
 * state/page timer in steps, vx/vy the talk message/page while talking,
 * vz packs the state (bits 0-1), the cutscene phase (bits 2-3) and
 * mCannonOpened (bit 4). The baked variant byte is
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
#define RB_PAGE_STEPS 160u    /* per-page timeout when A is not pressed */
#define RB_CANNON_MSG_STEPS 90u
#define RB_CANNON_PAN_STEPS 30u
#define ACTOR_UPDATE_RANGE (200 * ONE)

/* Linked cannon shutter kind (baked where cannons exist); weak so other
 * stage binaries linking this file keep resolving. */
extern sm64ds_actor_kind_t actor_kind_cannon_shutter __attribute__((weak));

/* ObjectMessageIDToActualMessageID pair table (threshold, base),
 * extracted from the retail ARM9 binary at 0x0208ca68 (the decomp's
 * split data_0208eeec/eeee symbols are this one interleaved array). */
static const uint16_t rb_msg_pairs[][2]={
{0,0},{100,4},{120,13},{130,22},{200,23},{1000,42},
{1050,51},{1100,56},{1150,59},{1200,62},{1250,64},{1300,76},
{1350,77},{1400,79},{1450,80},{1500,82},{1550,83},{1600,84},
{1650,86},{1700,87},{1750,88},{1800,92},{1850,102},{2000,131},
{2001,135},{2002,139},{2003,143},{2011,154},{2012,158},{2050,162},
{2100,166},{2150,167},{2163,179},{2200,180},{2250,182},{2300,183},
{2350,184},{2400,186},{2450,187},{2500,188},{2550,189},{2600,196},
{2650,202},{2700,203},{2750,204},{2758,215},{2759,219},{2760,223},
{2761,227},{2762,231},{2763,235},{2800,236},{2801,240},{2802,244},
{2803,248},{2804,252},{2805,256},{2806,260},{2807,264},{2808,268},
{2809,272},{2810,276},{2811,280},{2815,287},{2816,291},{2817,295},
{2818,299},{2823,307},{2835,322},{2850,330},{2855,338},{2856,342},
{2857,346},{3000,352},{3050,353},{3100,354},{3150,355},{3200,356},
{3250,359},{3300,360},{3350,361},{3400,362},{3450,363},{3500,364},
{3550,365},{3600,366},{3650,367},{3700,368},{3750,369},{3800,373},
{3850,387},{3870,397},{5000,406},{5040,435},{5100,436},{6000,548},
{7000,590},{8000,630}};

static uint16_t rb_remap(uint16_t id) {
    for (int i = 0x61; i > 0; --i) {
        if (rb_msg_pairs[i][0] > id && rb_msg_pairs[i - 1][0] <= id)
            return (uint16_t)((id - rb_msg_pairs[i - 1][0]) + rb_msg_pairs[i - 1][1]);
    }
    return id;
}

/* Red-coin tutor first-talk flag (DS save flags2 bit 0x8000; reset at
 * kind init). Talk message/page live in vx/vy while talking. */
static uint8_t s_rb_redcoin_seen;

/* Advance one dialogue page on A or on timeout; returns 1 on the last
 * page (message finished). tm is the page timer, vy the page. */
static int rb_talk_advance(sm64ds_actor_kind_t* k, uint32_t i,
                           const sm64ds_player_t* pl) {
    const uint8_t pages = sm64ds_dialogue_pages((uint16_t)k->vx[i]);
    if (pl->talk_advance || (k->tm[i] != 0 && --k->tm[i] == 0)) {
        if (k->vy[i] + 1 < (int32_t)(pages ? pages : 1)) {
            ++k->vy[i];
            k->tm[i] = RB_PAGE_STEPS;
            return 0;
        }
        return 1;
    }
    return 0;
}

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
    s_rb_redcoin_seen = 0;
    for (uint32_t i = 0; i < k->count; ++i) {
        k->vx[i] = k->vy[i] = 0;             /* talk message/page */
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
                const int opened = (k->vz[i] & RB_OPENED_BIT) != 0;
                /* Message pick (UpdateTalk case 0, Mario offset 0):
                 * red-coin tutor lines, cannon post line once opened,
                 * otherwise the remapped placement param (0xffff = 0). */
                uint16_t msg;
                if (variant == 3) {
                    msg = s_rb_redcoin_seen ? 0x15c : 0x15b;
                    s_rb_redcoin_seen = 1;
                } else {
                    msg = k->tgt[i] == 0xFFFF ? 0 : rb_remap(k->tgt[i]);
                    if (cannon_role && opened && shutter < 0) ++msg;
                }
                k->vx[i] = msg;             /* talk message (vx) */
                k->vy[i] = 0;               /* talk page (vy) */
                k->tm[i] = RB_PAGE_STEPS;
                /* bit5: cannon opening pending after this talk; the
                 * opened bit (mCannonOpened) survives the entry. */
                k->vz[i] = (k->vz[i] & ~(0x0Fu | (1u << 5))) | RB_TALK |
                           (shutter >= 0 ? (1u << 5) : 0);
            }
        } else if (state == RB_TALK) {
            hit->player_talk = 1;
            hit->talk_msg = (uint16_t)k->vx[i];
            hit->talk_page = (uint8_t)k->vy[i];
            if (!pl->dead)
                k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], sat_atan2_16(dx, dz),
                                                      RB_TURN_TALK);
            if (rb_talk_advance(k, i, pl)) {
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
                    /* Closing message (cutscene step 4): post line. */
                    k->vx[i] = (k->tgt[i] == 0xFFFF ? 0 : rb_remap(k->tgt[i])) + 1;
                    k->vy[i] = 0;
                    k->tm[i] = RB_PAGE_STEPS;
                }
            } else {
                hit->talk_msg = (uint16_t)k->vx[i];
                hit->talk_page = (uint8_t)k->vy[i];
                if (!pl->dead)
                    k->ang[i] = sm64ds_actor_approach_ang(k->ang[i], sat_atan2_16(dx, dz),
                                                          RB_TURN_TALK);
                if (rb_talk_advance(k, i, pl)) {
                    k->vz[i] = (k->vz[i] & ~0x3Fu) | RB_OPENED_BIT;  /* idle, opened */
                }
            }
        }
        k->yaw_live[i] = (int16_t)(((uint32_t)k->ang[i] * 360u) >> 16);
        (void)sm64ds_actor_world_scaled(k, i, ONE);
    }
}
