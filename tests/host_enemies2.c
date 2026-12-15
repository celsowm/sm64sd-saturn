/* Host tests for the Chain Chomp (wanwan.c), iron ball (ironball.c) and
 * King Bob-omb (boss.c) ports on flat/sloped floors. State ids in vz match
 * the packing documented at the top of each behavior file. */
#include "actors/actor.h"
#include "actors/behaviors/behaviors.h"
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

enum { N = 1 };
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
    kind.positions = positions; kind.yaw_deg = yaw0; kind.count = N;
    kind.pos = pos; kind.yaw_live = yawv; kind.st = st; kind.tm = tm; kind.ang = ang;
    kind.tgt = tgt; kind.turn = turn; kind.vx = vx; kind.vy = vy; kind.vz = vz; kind.worlds = worlds;
    pos[0] = positions[0]; yawv[0] = yaw0[0]; st[0] = SM64DS_ACTOR_IDLE; tm[0] = 0;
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
    kind.variant = variant; variant[0] = 1;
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
    kind.variant = variant; variant[0] = 1;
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

    /* Spawner-as-ball on the slope: starts at the default path speed,
     * rolls, breaks on blast and respawns at the dispenser. */
    setup_common(16 * O, 81 * O, 20 * O);
    kind.variant = variant; variant[0] = 0;
    sm64ds_ironball_init(&kind);
    assert(vz[0] > 0);                                  /* 10-unit start speed */
    for (int s = 0; s < 30; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
    }
    assert(pos[0].z > 25 * O);
    memset(&hit, 0, sizeof hit);
    hit.blast_x = pos[0].x; hit.blast_y = pos[0].y; hit.blast_z = pos[0].z;
    hit.blast_r = 4 * O;
    sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
    assert(st[0] == SM64DS_ACTOR_DEAD);
    for (int s = 0; s < 280; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_actor_behavior_update_ironball(&kind, &world, &mario, &hit);
    }
    assert(st[0] != SM64DS_ACTOR_DEAD);                 /* respawned at dispenser */
    use_world(flat_prisms);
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
    int saw_intro = 0, saw_activate = 0, saw_chase = 0;
    for (int s = 0; s < 500; ++s) {
        boss_step(&mario, &hit);
        const int32_t st = vz[0] & 0x1F;
        if (st == 1) saw_intro = 1;
        if (st == 2) saw_activate = 1;
        if (st == 3) { saw_chase = 1; break; }
    }
    assert(saw_intro && saw_activate && saw_chase);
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
    wanwan_tests();
    ironball_tests();
    boss_tests();
    puts("enemies2 ok");
    return 0;
}
