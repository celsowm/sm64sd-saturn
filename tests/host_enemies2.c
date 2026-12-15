/* Host tests for the Chain Chomp (wanwan.c), iron ball (ironball.c) and
 * King Bob-omb (boss.c) ports on flat/sloped floors. State ids in vz match
 * the packing documented at the top of each behavior file. */
#include "actors/actor.h"
#include "actors/behaviors/behaviors.h"
#include "ui/dialogue.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define O 65536

static const sm64ds_prism_t flat_prisms[] = {
    {.origin = {0, 0, 0}, .normal = {0, O, 0}, .edges = {{-O, 0, 0}, {0, 0, -O}, {O, 0, O}},
     .min = {0, 0, 0}, .max = {128 * O, 0, 128 * O}, .extent = 128 * O},
};
/* Slope descending toward +z: plane y = 96 - 0.75 z (normal 0.8/0.6). */
static const sm64ds_prism_t slope_prisms[] = {
    {.origin = {0, 96 * O, 0}, .normal = {0, 52429, 39322},
     .edges = {{-O, 0, 0}, {0, 0, -O}, {O, 0, O}},
     .min = {0, 0, 0}, .max = {128 * O, 96 * O, 128 * O}, .extent = 128 * O},
};
static sm64ds_collision_t world;
static uint32_t offsets[17];
static uint16_t indices[16];

enum { N = 8 };
static sat_vec3_t positions[N];
static const int16_t yaw0[N] = {0};
static sat_vec3_t pos[N];
static int16_t yawv[N];
static uint8_t st[N];
static uint16_t tm[N], ang[N], tgt[N], turn[N];
static int32_t vx[N], vy[N], vz[N];
static sat_mat4_t worlds[N];
static sm64ds_actor_kind_t kind;

static void use_world(const sm64ds_prism_t* prisms) {
    world = (sm64ds_collision_t){prisms, offsets, indices, 1, 4, 4, 0, 0, 0, 0u, 0, 0, 0, 0, 0};
}
static void setup_common(int32_t x, int32_t y, int32_t z) {
    memset(&kind, 0, sizeof kind);
    positions[0] = (sat_vec3_t){x, y, z};
    kind.positions = positions; kind.yaw_deg = yaw0; kind.count = 1;
    kind.acap = 1; kind.live = 1; kind.path_defs = NULL; kind.path_nodes = NULL; kind.path_count = 0;
    kind.pos = pos; kind.yaw_live = yawv; kind.st = st; kind.tm = tm; kind.ang = ang;
    kind.tgt = tgt; kind.turn = turn; kind.vx = vx; kind.vy = vy; kind.vz = vz; kind.worlds = worlds;
    pos[0] = positions[0]; yawv[0] = yaw0[0]; st[0] = SM64DS_ACTOR_IDLE; tm[0] = 0; turn[0] = 0;
}

/* Bombhei/coin stub kinds for the throw-bomb test (spawn targets). */
sm64ds_actor_kind_t actor_kind_bombhei;
sm64ds_actor_kind_t actor_kind_coin;
static sat_vec3_t bmb_pos[2], bmb_positions[2];
static int16_t bmb_yawv[2], bmb_yawd[2];
static uint8_t bmb_st[2], bmb_variant[2];
static uint16_t bmb_tm[2], bmb_ang[2], bmb_tgt[2], bmb_turn[2];
static int32_t bmb_vx[2], bmb_vy[2], bmb_vz[2];
static sat_mat4_t bmb_worlds[2];
static sat_vec3_t coin_pos[4];
static int16_t coin_yawv[4];
static uint8_t coin_st[4];
static uint16_t coin_tm[4];
static sat_mat4_t coin_worlds[4];

/* Cannon shutter stub kind for the buddy cannon-opening test. */
sm64ds_actor_kind_t actor_kind_cannon_shutter;
static sat_vec3_t cs_pos[1];
static uint8_t cs_st[1], cs_variant[1];
static uint16_t cs_tm[1];
static int32_t cs_vz[1];
static sat_mat4_t cs_worlds[1];

/* ---- Dialogue table (extracted DS lines, 5 lines per page) ---- */
static void dialogue_tests(void) {
    const char* t = sm64ds_dialogue_text(0x83);
    assert(t && strncmp(t, "You there", 9) == 0);
    assert(sm64ds_dialogue_lines(0x83) == 16);
    assert(sm64ds_dialogue_pages(0x83) == 4);
    assert(sm64ds_dialogue_lines(0x96) == 13);
    const char* last = sm64ds_dialogue_line(0x83, 15);
    assert(last && strncmp(last, "sadly", 5) == 0);
    assert(sm64ds_dialogue_line(0x83, 16) == 0);
    assert(sm64ds_dialogue_text(0x1234) == 0);
    assert(sm64ds_dialogue_pages(0x1234) == 0);
}

/* ---- Bob-omb Buddy (states 0 idle 1 talk 2 cannon; variant from the
 *      baked X-angle byte: 1 pan / 2 cut / 3 red-coin / other generic) ---- */
static void red_tests(void) {
    sm64ds_actor_hit_t hit;
    sm64ds_player_t mario = {.feet = {50 * O, 0, 55 * O}};
    static uint8_t rvariant[1];
    sm64ds_actor_kind_t* sh = &actor_kind_cannon_shutter;

    memset(sh, 0, sizeof *sh);
    sh->count = 1; sh->acap = 1; sh->live = 1;
    sh->pos = cs_pos; sh->st = cs_st; sh->tm = cs_tm; sh->vz = cs_vz;
    sh->variant = cs_variant; sh->worlds = cs_worlds;
    cs_pos[0] = (sat_vec3_t){90 * O, 0, 50 * O};
    cs_variant[0] = 1; cs_st[0] = SM64DS_ACTOR_IDLE; cs_vz[0] = 0;

    /* Cannon buddy: touch -> talk (locked) -> cannon -> shutter opens. */
    setup_common(50 * O, 0, 50 * O);
    kind.variant = rvariant; rvariant[0] = 1; turn[0] = 2003;
    sm64ds_red_bombhei_init(&kind);
    memset(&hit, 0, sizeof hit);
    sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
    assert((vz[0] & 3) == 1);                            /* TALK */
    int saw_talk_lock = 0, saw_cannon = 0, done = 0;
    int saw_pre_msg = 0, saw_post_msg = 0, saw_page = 0;
    for (int s = 0; s < 3000 && !done; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
        sm64ds_cannon_shutter_update(sh, &world, &mario, &hit);
        mario.talking = hit.player_talk;
        if ((vz[0] & 3) == 1 && hit.player_talk) saw_talk_lock = 1;
        if (hit.talk_msg == 0x8f) saw_pre_msg = 1;       /* remap(2003) */
        if (hit.talk_msg == 0x90) saw_post_msg = 1;      /* closing line */
        if (hit.talk_page > 0) saw_page = 1;
        if ((vz[0] & 3) == 2) saw_cannon = 1;
        if ((vz[0] & 3) == 0) done = 1;
    }
    assert(saw_talk_lock && saw_cannon && done);
    assert(saw_pre_msg && saw_post_msg && saw_page);
    assert((vz[0] & 0x10) != 0);                        /* mCannonOpened */
    assert((cs_vz[0] & 0xFF) == 2);                     /* shutter open */
    assert(cs_pos[0].y > 20 * O);                       /* lid risen */

    /* Second talk: plain message pause (post line), shutter stays open. */
    mario.talking = 0;
    int saw_cannon2 = 0, idle2 = 0, saw_post2 = 0;
    for (int s = 0; s < 1200 && !idle2; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
        mario.talking = hit.player_talk;
        if (hit.talk_msg == 0x90) saw_post2 = 1;
        if ((vz[0] & 3) == 2) saw_cannon2 = 1;
        if (s > 5 && (vz[0] & 3) == 0) idle2 = 1;
    }
    assert(idle2 && !saw_cannon2 && (cs_vz[0] & 0xFF) == 2 && saw_post2);

    /* Red-coin tutor: plain talk pause, no cannon. */
    setup_common(50 * O, 0, 50 * O);
    kind.variant = rvariant; rvariant[0] = 3; turn[0] = 65535;
    sm64ds_red_bombhei_init(&kind);
    mario.talking = 0;
    memset(&hit, 0, sizeof hit);
    sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
    assert((vz[0] & 3) == 1);
    int idle3 = 0, saw_redcoin_msg = 0;
    for (int s = 0; s < 1500 && !idle3; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
        mario.talking = hit.player_talk;
        if (hit.talk_msg == 0x15b) saw_redcoin_msg = 1;  /* first-talk line */
        if ((vz[0] & 3) == 0) idle3 = 1;
    }
    assert(idle3 && saw_redcoin_msg);

    /* Generic buddies: remap(2000) = 0x83, remap(2001) = 0x87; A-edge
     * advances pages (sim clears talk_advance after the actor step). */
    setup_common(50 * O, 0, 50 * O);
    kind.variant = rvariant; rvariant[0] = 255; turn[0] = 2000;
    sm64ds_red_bombhei_init(&kind);
    mario.talking = 0;
    memset(&hit, 0, sizeof hit);
    sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
    assert((vz[0] & 3) == 1);
    int saw83 = 0, idle4 = 0;
    for (int s = 0; s < 60 && !idle4; ++s) {
        memset(&hit, 0, sizeof hit);
        mario.talk_advance = 1;
        sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
        mario.talk_advance = 0;
        mario.talking = hit.player_talk;
        if (hit.talk_msg == 0x83) saw83 = 1;
        if (s > 2 && (vz[0] & 3) == 0) idle4 = 1;
    }
    assert(idle4 && saw83);
    setup_common(50 * O, 0, 50 * O);
    kind.variant = rvariant; rvariant[0] = 255; turn[0] = 2001;
    sm64ds_red_bombhei_init(&kind);
    mario.talking = 0;
    memset(&hit, 0, sizeof hit);
    sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
    assert((vz[0] & 3) == 1);
    int saw87 = 0;
    for (int s = 0; s < 60; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_red_bombhei_update(&kind, &world, &mario, &hit);
        mario.talking = hit.player_talk;
        if (hit.talk_msg == 0x87) saw87 = 1;
        if ((vz[0] & 3) == 0) break;
    }
    assert(saw87);

    /* Luigi-only buddy never appears for Mario. */
    setup_common(50 * O, 0, 50 * O);
    kind.variant = rvariant; rvariant[0] = 0; turn[0] = 0xB27;
    sm64ds_red_bombhei_init(&kind);
    assert(st[0] == SM64DS_ACTOR_HIDDEN);
    sh->count = 0;
}

/* Water-bomb stub kind (spawn target for enemy cannons). */
sm64ds_actor_kind_t actor_kind_waterbomb;
static sat_vec3_t wb_pos[4];
static int16_t wb_yawv[4];
static uint8_t wb_st[4];
static uint16_t wb_tm[4], wb_ang[4], wb_tgt[4], wb_turn[4];
static int32_t wb_vx[4], wb_vy[4], wb_vz[4];
static sat_mat4_t wb_worlds[4];

/* ---- Cannon (states 0 aim 1 fire 2 wait 3 load, packed in vz) ---- */
static void cannon_tests(void) {
    sm64ds_actor_hit_t hit;
    sm64ds_player_t mario = {.feet = {50 * O, 0, 54 * O}};
    static uint8_t cvariant[1];
    sm64ds_actor_kind_t* sh = &actor_kind_cannon_shutter;

    /* Rider cannon (variant 2): touch -> rise -> turn -> aim -> fire. */
    setup_common(50 * O, 0, 50 * O);
    kind.variant = cvariant; cvariant[0] = 2;
    sh->count = 1; sh->acap = 1; sh->live = 1;
    sh->pos = cs_pos; sh->st = cs_st; sh->tm = cs_tm; sh->vz = cs_vz;
    sh->variant = cs_variant; sh->worlds = cs_worlds;
    cs_pos[0] = (sat_vec3_t){50 * O, 0, 50 * O}; cs_variant[0] = 1; cs_vz[0] = 2;
    sm64ds_cannon_init(&kind);
    assert(pos[0].y < 0);                              /* sunk below grade */
    memset(&hit, 0, sizeof hit);
    sm64ds_cannon_update(&kind, &world, &mario, &hit);
    assert(((vz[0] >> 2) & 3) == 3);                     /* LOAD entered */
    memset(&hit, 0, sizeof hit);
    sm64ds_cannon_update(&kind, &world, &mario, &hit);
    assert(hit.player_carried == 1);                    /* rider pinned */
    int aiming = 0;
    for (int s = 0; s < 200 && !aiming; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_cannon_update(&kind, &world, &mario, &hit);
        if (((vz[0] >> 4) & 7) == 3) aiming = 1;
    }
    assert(aiming && pos[0].y == -335520);              /* risen to spawn height */
    mario.yaw = 0x4000;
    mario.cannon_pitch = 1;
    for (int s = 0; s < 10; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_cannon_update(&kind, &world, &mario, &hit);
    }
    assert(ang[0] == 0x4000 && turn[0] > 0x2000);       /* barrel follows aim */
    mario.cannon_pitch = 0;
    mario.cannon_fire = 1;
    memset(&hit, 0, sizeof hit);
    sm64ds_cannon_update(&kind, &world, &mario, &hit);
    assert(hit.player_launched == 1 && hit.player_carried == 0);
    assert(hit.launch_vy > 0 && hit.launch_vx > 0 && hit.launch_vz < 1000);
    mario.cannon_fire = 0;
    int waited = 0;
    for (int s = 0; s < 400 && !waited; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_cannon_update(&kind, &world, &mario, &hit);
        if (((vz[0] >> 2) & 3) == 2) waited = 1;
    }
    assert(waited);                                     /* sunk back to WAIT */

    /* Enemy cannon (variant 0): aims, then fires a water bomb. */
    {
        sm64ds_actor_kind_t* w = &actor_kind_waterbomb;
        memset(w, 0, sizeof *w);
        w->count = 0; w->acap = 4; w->live = 0; w->behavior = SM64DS_ACTOR_WATERBOMB;
        w->pos = wb_pos; w->yaw_live = wb_yawv; w->st = wb_st; w->tm = wb_tm;
        w->ang = wb_ang; w->tgt = wb_tgt; w->turn = wb_turn;
        w->vx = wb_vx; w->vy = wb_vy; w->vz = wb_vz; w->worlds = wb_worlds;
        wb_st[0] = wb_st[1] = wb_st[2] = wb_st[3] = SM64DS_ACTOR_HIDDEN;

        setup_common(50 * O, 0, 50 * O);
        kind.variant = cvariant; cvariant[0] = 0;
        sm64ds_cannon_init(&kind);
        mario.feet = (sat_vec3_t){50 * O, 0, 120 * O};
        int fired = 0;
        for (int s = 0; s < 900 && !fired; ++s) {
            memset(&hit, 0, sizeof hit);
            sm64ds_cannon_update(&kind, &world, &mario, &hit);
            if (w->live >= 1 && wb_st[0] != SM64DS_ACTOR_HIDDEN) fired = 1;
        }
        assert(fired && wb_vy[0] > 0 && (wb_vx[0] != 0 || wb_vz[0] != 0));
    }

    /* Water bomb: falls, bounces toward the player, bursts; touch hurts. */
    {
        sm64ds_actor_kind_t* w = &actor_kind_waterbomb;
        wb_st[0] = SM64DS_ACTOR_IDLE;
        wb_pos[0] = (sat_vec3_t){50 * O, 20 * O, 50 * O};
        wb_vx[0] = 0; wb_vy[0] = 0; wb_vz[0] = 307200; wb_tm[0] = 0; wb_turn[0] = 0;
        mario.feet = (sat_vec3_t){50 * O, 0, 120 * O}; mario.invuln = 0;
        int burst = 0;
        for (int s = 0; s < 1500 && !burst; ++s) {
            memset(&hit, 0, sizeof hit);
            sm64ds_waterbomb_update(w, &world, &mario, &hit);
            if (wb_st[0] == SM64DS_ACTOR_HIDDEN) burst = 1;
        }
        assert(burst);
        /* Touch: hurt 1 + burst. */
        wb_st[0] = SM64DS_ACTOR_IDLE;
        wb_pos[0] = (sat_vec3_t){50 * O, 0, 50 * O};
        wb_vx[0] = wb_vy[0] = wb_vz[0] = 0; wb_tm[0] = 0; wb_turn[0] = 0;
        mario.feet = (sat_vec3_t){50 * O, 0, 53 * O}; mario.invuln = 0;
        memset(&hit, 0, sizeof hit);
        sm64ds_waterbomb_update(w, &world, &mario, &hit);
        assert(hit.damage == 1 && wb_st[0] == SM64DS_ACTOR_HIDDEN);
        actor_kind_waterbomb.live = 0;
    }
    sh->count = 0;
}

/* Stump/shutter stub kinds the wanwan port looks up weakly. The stump
 * sits at pile index count-wanwan.count+i = 1 (after one level pile). */
sm64ds_actor_kind_t actor_kind_pile;
sm64ds_actor_kind_t actor_kind_wanwan_shutter;
static uint16_t stump_tm[2];
static sat_vec3_t fence_pos[1];
static uint8_t fence_st[1];

/* ---- Pile (tm = steps left, turn = attack cooldown in steps) ---- */
static void pile_tests(void) {
    sm64ds_actor_hit_t hit;
    sm64ds_player_t mario = {.feet = {50 * O, 0, 52 * O}};

    setup_common(50 * O, 0, 50 * O);
    kind.behavior = SM64DS_ACTOR_PILE;
    sm64ds_pile_init(&kind);
    assert(tm[0] == 3 && pos[0].y == 0);

    /* Pound landing on the pile sinks one step (60 DS units). */
    mario.pound_landed = 1;
    memset(&hit, 0, sizeof hit);
    sm64ds_pile_update(&kind, &world, &mario, &hit);
    assert(tm[0] == 2 && pos[0].y == -251640);

    /* Cooldown blocks an immediate second sink. */
    memset(&hit, 0, sizeof hit);
    sm64ds_pile_update(&kind, &world, &mario, &hit);
    assert(tm[0] == 2);

    /* After the cooldown, two more pounds sink it fully; then it stops. */
    mario.pound_landed = 0;
    for (int s = 0; s < 30; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_pile_update(&kind, &world, &mario, &hit);
    }
    const int32_t y_before = pos[0].y;
    mario.pound_landed = 1;
    memset(&hit, 0, sizeof hit);
    sm64ds_pile_update(&kind, &world, &mario, &hit);
    assert(tm[0] == 1 && pos[0].y == y_before - 251640);
    mario.pound_landed = 0;
    for (int s = 0; s < 30; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_pile_update(&kind, &world, &mario, &hit);
    }
    mario.pound_landed = 1;
    memset(&hit, 0, sizeof hit);
    sm64ds_pile_update(&kind, &world, &mario, &hit);
    assert(tm[0] == 0 && pos[0].y == y_before - 2 * 251640);
    const int32_t y_sunk = pos[0].y;
    memset(&hit, 0, sizeof hit);
    sm64ds_pile_update(&kind, &world, &mario, &hit);
    assert(tm[0] == 0 && pos[0].y == y_sunk);
}

/* ---- Player ground pound (state machine in play.c) ---- */
static void pound_tests(void) {
    sm64ds_player_t p = {.feet = {50 * O, 20 * O, 50 * O}, .max_health = 8, .health = 8};

    p.pound_input = 1;
    sm64ds_player_step(&p, &world, 0, 0, 0, 0);
    assert(p.pounding == 1 && p.velocity_y <= -5 * O);
    int landed = 0;
    for (int s = 0; s < 40 && !landed; ++s) {
        sm64ds_player_step(&p, &world, 0, 0, 0, 0);
        if (p.grounded) landed = 1;
    }
    assert(landed && p.pound_landed == 1 && p.pounding == 0);
    sm64ds_player_step(&p, &world, 0, 0, 0, 0);
    assert(p.pound_landed == 0);                        /* cleared next step */

    /* Punch: airborne press does nothing; grounded press starts the
     * swing along the facing (yaw 0 -> +z). */
    p.feet = (sat_vec3_t){50 * O, 20 * O, 50 * O}; p.grounded = 0; p.velocity_y = 0; p.yaw = 0;
    p.punch_input = 1;
    sm64ds_player_step(&p, &world, 0, 0, 0, 0);
    assert(p.punching == 0);
    p.feet = (sat_vec3_t){50 * O, 0, 50 * O}; p.grounded = 1;
    p.punch_input = 1;
    sm64ds_player_step(&p, &world, 0, 0, 0, 0);
    assert(p.punching == 8 && p.punch_dx == 0 && p.punch_dz == O);
}

/* ---- Chain Chomp (state ids: 0 wait 1 walk 2 attack 3 escape 4 bomb
 *      5 giant; turn = chain extension x16) ---- */
static void wanwan_tests(void) {
    sm64ds_actor_hit_t hit;
    sm64ds_player_t mario = {.feet = {50 * O, 0, 120 * O}};

    setup_common(50 * O, 0, 50 * O);
    sm64ds_wanwan_init(&kind);
    assert((vz[0] & 0x7) == 1);                         /* WALK */
    assert(turn[0] == 1280);                            /* slack extension */
    assert(pos[0].y == 838800);                         /* rest lift DSD(200) */

    /* Hops toward a far player but the chain holds it near the post. */
    int saw_air = 0;
    for (int s = 0; s < 600; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
        if (pos[0].y > 838800 + O / 2) saw_air = 1;
        const double dx = (pos[0].x - 50 * O) / 65536.0, dz = (pos[0].z - 50 * O) / 65536.0;
        assert(sqrt(dx * dx + dz * dz) < 58.0);         /* max-extension leash */
    }
    assert(saw_air);
    assert(pos[0].z > 70 * O);                          /* advanced toward Mario */

    /* Close front player: lunge (ATTACK, extension to max) once the
     * walk timer expires (preset here; the timer path is covered by the
     * wander case above running past it). */
    setup_common(50 * O, 0, 50 * O);
    sm64ds_wanwan_init(&kind);
    tm[0] = 0;
    mario.feet = (sat_vec3_t){50 * O, 0, 70 * O};
    int saw_attack = 0, saw_max = 0;
    for (int s = 0; s < 400 && !saw_attack; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
        if ((vz[0] & 0x7) == 2) saw_attack = 1;
        if (turn[0] >= 1600) saw_max = 1;
    }
    assert(saw_attack);
    for (int s = 0; s < 200 && !saw_max; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
        if (turn[0] >= 1600) saw_max = 1;
    }
    assert(saw_max);

    /* Front contact hurts for 3. */
    setup_common(50 * O, 0, 50 * O);
    sm64ds_wanwan_init(&kind);
    mario.feet = (sat_vec3_t){50 * O, 0, 55 * O};
    int hurt3 = 0;
    for (int s = 0; s < 300 && !hurt3; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
        if (hit.count && hit.damage == 3) hurt3 = 1;
    }
    assert(hurt3);

    /* Explosion below the chain: bomb damage pop-up state 4. */
    setup_common(50 * O, 0, 50 * O);
    sm64ds_wanwan_init(&kind);
    mario.feet = (sat_vec3_t){50 * O, 0, 120 * O};
    memset(&hit, 0, sizeof hit);
    hit.blast_x = pos[0].x; hit.blast_y = pos[0].y; hit.blast_z = pos[0].z;
    hit.blast_r = 4 * O;
    sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
    assert((vz[0] & 0x7) == 4);

    /* Escape demo: stump sunk -> chain breaks, fence breaks, chomp gone. */
    setup_common(50 * O, 0, 50 * O);
    sm64ds_wanwan_init(&kind);
    actor_kind_pile.count = 2;
    actor_kind_pile.tm = stump_tm;
    stump_tm[0] = 3; stump_tm[1] = 0;
    actor_kind_wanwan_shutter.count = 1;
    actor_kind_wanwan_shutter.pos = fence_pos;
    actor_kind_wanwan_shutter.st = fence_st;
    fence_pos[0] = (sat_vec3_t){90 * O, 0, 50 * O};
    fence_st[0] = SM64DS_ACTOR_IDLE;
    mario.feet = (sat_vec3_t){50 * O, 0, 120 * O};
    memset(&hit, 0, sizeof hit);
    sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
    assert((vz[0] & 0x7) == 3 && (vz[0] & 0x8));        /* ESCAPE + broken */
    int gone = 0;
    for (int s = 0; s < 900 && !gone; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_wanwan(&kind, &world, &mario, &hit);
        if (st[0] == SM64DS_ACTOR_DEAD) gone = 1;
    }
    assert(gone && fence_st[0] == SM64DS_ACTOR_HIDDEN);
    actor_kind_pile.count = 0;
    actor_kind_wanwan_shutter.count = 0;
}

/* ---- Iron ball (variant kinds 0 spawner-as-ball, 1 free, 3 roll-off) ---- */
static void ironball_tests(void) {
    sm64ds_actor_hit_t hit;
    sm64ds_player_t mario = {.feet = {400 * O, 0, 400 * O}};
    static uint8_t variant[N];

    /* Flat ground, free roll at rest: no slope, no motion. */
    setup_common(50 * O, 0, 50 * O);
    kind.variant = variant; turn[0] = 0xF01;            /* kind 1 param */
    sm64ds_ironball_init(&kind);
    for (int s = 0; s < 60; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
    }
    assert(pos[0].x == 50 * O && pos[0].z == 50 * O && vx[0] == 0 && vz[0] == 0);

    /* Contact hurts for 2. */
    mario.feet = (sat_vec3_t){50 * O, 0, 55 * O};
    memset(&hit, 0, sizeof hit);
    sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
    assert(hit.count == 1 && hit.damage == 2);
    mario.feet = (sat_vec3_t){400 * O, 0, 400 * O};

    /* Slope: free ball accelerates downhill (+z) following the slope.
     * x=16 keeps it inside the fixture triangle (x + z <= 128). */
    use_world(slope_prisms);
    setup_common(16 * O, 81 * O, 20 * O);
    kind.variant = variant; turn[0] = 0xF01;
    sm64ds_ironball_init(&kind);
    int32_t vz20 = 0;
    for (int s = 0; s < 50; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
        if (s == 20) vz20 = vz[0];
    }
    assert(vz[0] > vz20 && vz20 > 0);
    assert(pos[0].z > 30 * O && pos[0].z < 110 * O);
    const double expect_y = 96.0 - 0.75 * (pos[0].z / 65536.0);
    assert(pos[0].y / 65536.0 > expect_y - 2.0 && pos[0].y / 65536.0 < expect_y + 2.0);

    /* True spawner on flat ground: hidden dispenser spawns a kind 2
     * path ball into a spare slot when the player is in the band below;
     * the ball follows the baked nodes, wraps to roll-off, breaks on
     * blast (slot released) and the dispenser replaces it. */
    use_world(flat_prisms);
    {
        static const uint32_t defs[] = {0u | (3u << 16)};
        static const sat_vec3_t nodes[] = {
            {50 * O, 0, 60 * O}, {50 * O, 0, 90 * O}, {50 * O, 0, 115 * O}};
        setup_common(50 * O, 20 * O, 50 * O);
        kind.variant = variant; turn[0] = 0x20;         /* kind 0, spawns kind 2 path 0 */
        kind.acap = 3; kind.live = 1;
        kind.path_defs = defs; kind.path_nodes = nodes; kind.path_count = 1;
        st[1] = SM64DS_ACTOR_HIDDEN; st[2] = SM64DS_ACTOR_HIDDEN;   /* kind_init spare seeding */
        sm64ds_ironball_init(&kind);
        assert(st[0] == SM64DS_ACTOR_HIDDEN);           /* dispenser draws nothing */
        mario.feet = (sat_vec3_t){50 * O, 0, 120 * O};
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
        assert(kind.live == 2 && st[1] != SM64DS_ACTOR_HIDDEN);
        assert((turn[1] & 7) == 2);                     /* spawned path kind */
        int max_z = 0, saw_rolloff = 0;
        for (int s = 0; s < 900; ++s) {
            memset(&hit, 0, sizeof hit);
            sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
            if (pos[1].z / 65536 > max_z) max_z = (int)(pos[1].z / 65536);
            if ((turn[1] & 7) == 3) { saw_rolloff = 1; break; }
        }
        assert(max_z > 80 && saw_rolloff);
        /* Blast releases the spawned slot; the dispenser replaces it. */
        memset(&hit, 0, sizeof hit);
        hit.blast_x = pos[1].x; hit.blast_y = pos[1].y; hit.blast_z = pos[1].z;
        hit.blast_r = 4 * O;
        sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
        assert(st[1] == SM64DS_ACTOR_HIDDEN);
        int respawned = 0;
        for (int s = 0; s < 400 && !respawned; ++s) {
            memset(&hit, 0, sizeof hit);
            sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
            if (st[1] != SM64DS_ACTOR_HIDDEN) respawned = 1;
        }
        assert(respawned);
        mario.feet = (sat_vec3_t){400 * O, 0, 400 * O};
    }
}

/* ---- King Bob-omb (states: 0 inactive 1 intro 2 activate 3 chase
 *      4 held 5 thrown 8 damaged 10 getup 11 grab 12 carry 13 throw
 *      14 walk-home; ids mirror the packing comment in boss.c) ---- */
static void boss_setup(int32_t x, int32_t z) {
    setup_common(x, 0, z);
    kind.behavior = SM64DS_ACTOR_BOSS;
    kind.hp = 3;
    kind.top = 20 * O;
    kind.radius = 10 * O;
    sm64ds_boss_init(&kind);
}
static void boss_step(sm64ds_player_t* mario, sm64ds_actor_hit_t* hit) {
    memset(hit, 0, sizeof *hit);
    sm64ds_actor_behavior_update_boss(&kind, &world, mario, hit);
}

static void boss_tests(void) {
    sm64ds_actor_hit_t hit;
    sm64ds_player_t mario = {.feet = {64 * O, 0, 20 * O}};

    /* Inactive while Mario is far behind. */
    boss_setup(40 * O, 40 * O);
    mario.feet = (sat_vec3_t){40 * O, 0, 8 * O};
    for (int s = 0; s < 30; ++s) boss_step(&mario, &hit);
    assert((vz[0] & 0x1F) == 0 && pos[0].x == 40 * O && pos[0].z == 40 * O);

    /* Approach: intro -> activate -> chase, walking after Mario. Mario
     * starts 17 units ahead: inside the 300-unit (19.2) intro trigger,
     * outside the 15.8 grab-contact range so CHASE is sampled cleanly. */
    mario.feet = (sat_vec3_t){52 * O, 0, 52 * O};
    int saw_intro = 0, saw_activate = 0, saw_chase = 0, saw_intro_lock = 0;
    int saw_intro_msg = 0, saw_intro_page = 0;
    for (int s = 0; s < 1500; ++s) {
        boss_step(&mario, &hit);
        const int32_t st = vz[0] & 0x1F;
        if (st == 1) { saw_intro = 1; if (hit.player_talk) saw_intro_lock = 1; }
        if (hit.talk_msg == 0x96) saw_intro_msg = 1;
        if (hit.talk_page > 0) saw_intro_page = 1;
        if (st == 2) saw_activate = 1;
        if (st == 3) { saw_chase = 1; break; }
    }
    assert(saw_intro && saw_intro_lock && saw_activate && saw_chase);
    assert(saw_intro_msg && saw_intro_page);
    const double dx0 = (pos[0].x - 52 * O) / 65536.0, dz0 = (pos[0].z - 52 * O) / 65536.0;
    const double d0 = sqrt(dx0 * dx0 + dz0 * dz0);
    for (int s = 0; s < 60; ++s) boss_step(&mario, &hit);
    const double dx1 = (pos[0].x - 52 * O) / 65536.0, dz1 = (pos[0].z - 52 * O) / 65536.0;
    assert(sqrt(dx1 * dx1 + dz1 * dz1) < d0 - 0.5);     /* closed the distance */

    /* Stomp bounce: no damage either way in CHASE. */
    boss_setup(40 * O, 40 * O);
    vz[0] = 3;                                          /* CHASE */
    vx[0] = 15360;
    mario.feet = (sat_vec3_t){40 * O, 22 * O, 40 * O}; mario.velocity_y = -O;
    boss_step(&mario, &hit);
    assert(hit.bounce == 1 && kind.hp_left == 3 && (vz[0] & 0x1F) == 3);
    mario.velocity_y = 0;

    /* Front contact: king grabs the player, carries, throws (damage 2). */
    boss_setup(40 * O, 40 * O);
    vz[0] = 3; vx[0] = 15360;
    mario.feet = (sat_vec3_t){40 * O, 0, 46 * O};
    int saw_grab = 0, saw_carry = 0, saw_launch = 0;
    for (int s = 0; s < 400; ++s) {
        boss_step(&mario, &hit);
        const int32_t st = vz[0] & 0x1F;
        if (st == 11) saw_grab = 1;
        if (st == 12) {
            saw_carry = 1;
            assert(hit.player_carried == 1);
        }
        if (hit.player_launched) { saw_launch = 1; assert(hit.damage == 2); break; }
    }
    assert(saw_grab && saw_carry && saw_launch);

    /* Player grab from behind, throw, landing costs 1 HP (damaged). */
    boss_setup(32 * O, 32 * O);
    vz[0] = 3; vx[0] = 15360;
    mario.feet = (sat_vec3_t){32 * O, 0, 26 * O};
    memset(&hit, 0, sizeof hit);
    sm64ds_actor_grab(&kind, &mario, 1, 0, &hit);
    assert((vz[0] & 0x1F) == 4 && sm64ds_actor_held(&kind));   /* HELD */
    for (int s = 0; s < 5; ++s) boss_step(&mario, &hit);
    assert(pos[0].z < 32 * O);                          /* in Mario's hands behind him */
    memset(&hit, 0, sizeof hit);
    sm64ds_actor_grab(&kind, &mario, 0, 1, &hit);
    assert((vz[0] & 0x1F) == 5);                        /* THROWN */
    assert(vy[0] == 122880 && vx[0] == 61440);          /* DS launch speeds */
    int saw_damaged = 0;
    for (int s = 0; s < 400; ++s) {
        boss_step(&mario, &hit);
        if ((vz[0] & 0x1F) == 8) { saw_damaged = 1; break; }
    }
    assert(saw_damaged && kind.hp_left == 2);

    /* ThrowBomb: front chase spawns + launches a lit bomb; its first
     * detonation drops a coin, the second does not. */
    {
        sm64ds_actor_kind_t *bk = &actor_kind_bombhei;
        sm64ds_actor_kind_t *ck = &actor_kind_coin;
        memset(bk, 0, sizeof *bk); memset(ck, 0, sizeof *ck);
        bk->count = 0; bk->acap = 2; bk->live = 0; bk->behavior = SM64DS_ACTOR_BOMBHEI;
        bk->pos = bmb_pos; bk->positions = bmb_positions;
        bk->yaw_live = bmb_yawv; bk->yaw_deg = bmb_yawd;
        bk->st = bmb_st; bk->tm = bmb_tm; bk->vx = bmb_vx; bk->vy = bmb_vy; bk->vz = bmb_vz;
        bk->ang = bmb_ang; bk->tgt = bmb_tgt; bk->turn = bmb_turn;
        bk->variant = bmb_variant; bk->worlds = bmb_worlds;
        bmb_st[0] = bmb_st[1] = SM64DS_ACTOR_HIDDEN;
        bmb_positions[0] = (sat_vec3_t){40 * O, 0, 40 * O};
        bmb_positions[1] = bmb_positions[0];
        ck->count = 0; ck->acap = 4; ck->live = 0; ck->behavior = SM64DS_ACTOR_COIN;
        ck->coin_value = 1; ck->radius = 8 * O;
        ck->pos = coin_pos; ck->yaw_live = coin_yawv; ck->st = coin_st;
        ck->tm = coin_tm; ck->worlds = coin_worlds;
        coin_st[0] = coin_st[1] = coin_st[2] = coin_st[3] = SM64DS_ACTOR_HIDDEN;

        boss_setup(40 * O, 40 * O);
        vz[0] = 3; vx[0] = 15360; ang[0] = 0; tgt[0] = 0;
        mario.feet = (sat_vec3_t){40 * O, 0, 60 * O};
        int saw_throw = 0;
        for (int s = 0; s < 10 && !saw_throw; ++s) {
            boss_step(&mario, &hit);
            if ((vz[0] & 0x1F) == 16) saw_throw = 1;    /* THROW_BOMB */
        }
        assert(saw_throw);
        assert(bk->live >= 1 && bk->st[0] != SM64DS_ACTOR_HIDDEN);
        assert(bmb_pos[0].y == 20 * O);                 /* held at hand height */
        int launched = 0;
        for (int s = 0; s < 80 && !launched; ++s) {
            boss_step(&mario, &hit);
            if ((bmb_vz[0] & 0xFF) == 4) launched = 1;  /* BMB_THROWN */
        }
        assert(launched && bmb_tm[0] == 240);
        int detonated = 0;
        for (int s = 0; s < 300 && !detonated; ++s) {
            memset(&hit, 0, sizeof hit);
            sm64ds_bombhei_update(bk, &world, &mario, &hit);
            if (hit.blast_r > 0) detonated = 1;
        }
        assert(detonated);
        assert(ck->live >= 1 && coin_st[0] == SM64DS_ACTOR_IDLE);
        assert(coin_pos[0].y == 503280);                /* DSD(120) above blast */
        /* Second detonation of the same bomb: no second coin. */
        bk->st[0] = SM64DS_ACTOR_IDLE; bk->vz[0] = 0; bk->ang[0] = 0;
        bk->vx[0] = bk->vy[0] = 0; bk->tm[0] = 1;
        bk->pos[0] = (sat_vec3_t){40 * O, 0, 40 * O};
        for (int s = 0; s < 5; ++s) {
            memset(&hit, 0, sizeof hit);
            sm64ds_bombhei_update(bk, &world, &mario, &hit);
        }
        assert(ck->live == 1);
        bk->count = 0; bk->live = 0; ck->count = 0; ck->live = 0;
    }

    /* Home talk: ReturnHome landing near the arena talks, then chases. */
    boss_setup(40 * O, 40 * O);
    vz[0] = 7 | (1 << 5);                               /* RETURN_HOME, ballistic phase */
    vx[0] = 0; vy[0] = -100000;
    pos[0] = (sat_vec3_t){40 * O, 4 * O, 44 * O};
    mario.feet = (sat_vec3_t){40 * O, 0, 50 * O};
    int saw_home_talk = 0, saw_chase2 = 0, lock2 = 0, saw_home_msg = 0;
    for (int s = 0; s < 600 && !saw_chase2; ++s) {
        boss_step(&mario, &hit);
        if ((vz[0] & 0x1F) == 17) { saw_home_talk = 1; if (hit.player_talk) lock2 = 1; }
        if (hit.talk_msg == 0x94) saw_home_msg = 1;
        if ((vz[0] & 0x1F) == 3) saw_chase2 = 1;
    }
    assert(saw_home_talk && lock2 && saw_chase2 && saw_home_msg);

    /* Defeat talk: final thrown landing talks before defeat lands. */
    boss_setup(40 * O, 40 * O);
    kind.hp_left = 1;
    vz[0] = 5;                                          /* THROWN */
    vx[0] = 61440; vy[0] = -100000;
    pos[0] = (sat_vec3_t){40 * O, 4 * O, 40 * O};
    mario.feet = (sat_vec3_t){40 * O, 0, 60 * O};
    int saw_defeat_talk = 0, saw_defeat_msg = 0;
    for (int s = 0; s < 600 && !(saw_defeat_talk && saw_defeat_msg); ++s) {
        boss_step(&mario, &hit);
        if ((vz[0] & 0x1F) == 18) saw_defeat_talk = 1;
        if (hit.talk_msg == 0x9a) saw_defeat_msg = 1;
    }
    assert(saw_defeat_talk && !kind.defeated && saw_defeat_msg);
    for (int s = 0; s < 600 && !kind.defeated; ++s) boss_step(&mario, &hit);
    assert(kind.defeated && st[0] == SM64DS_ACTOR_DEAD);

    /* Arena exit: player teleports far -> WALK_HOME. */
    boss_setup(40 * O, 40 * O);
    vz[0] = 3; vx[0] = 15360;
    mario.feet = (sat_vec3_t){40 * O, 0, 240 * O};
    boss_step(&mario, &hit);
    assert((vz[0] & 0x1F) == 14);
}

int main(void) {
    for (int i = 0; i < 17; ++i) offsets[i] = (uint32_t)i;
    for (int i = 0; i < 16; ++i) indices[i] = 0;
    use_world(flat_prisms);
    pile_tests();
    pound_tests();
    dialogue_tests();
    red_tests();
    wanwan_tests();
    ironball_tests();
    boss_tests();
    cannon_tests();
    puts("enemies2 ok");
    return 0;
}
