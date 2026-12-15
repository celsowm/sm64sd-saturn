/* Host test of the Bob-omb port (runtime/actors/behaviors/bombhei.c) on a flat floor.
 * saturn headers and the background module are stubbed by the test runner. */
#include "actors/actor.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#define O 65536

static const sm64ds_prism_t prisms[] = {
    {.origin = {0, 0, 0}, .normal = {0, O, 0}, .edges = {{-O, 0, 0}, {0, 0, -O}, {O, 0, O}},
     .min = {0, 0, 0}, .max = {128 * O, 0, 128 * O}, .extent = 128 * O},
};
static sm64ds_collision_t world;
static uint32_t offsets[17];
static uint16_t indices[16];

enum { N = 1 };
static sat_vec3_t positions[N] = {{50 * O, 0, 50 * O}};
static const int16_t yaw[N] = {0};
static uint8_t variant[N];
static sat_vec3_t pos[N];
static int16_t yawv[N];
static uint8_t st[N];
static uint16_t tm[N], ang[N], tgt[N], turn[N];
static int32_t vx[N], vy[N], vz[N];
static sat_mat4_t worlds[N];
static sm64ds_actor_kind_t kind;

static void setup(int v, int32_t x, int32_t z) {
    memset(&kind, 0, sizeof kind);
    positions[0] = (sat_vec3_t){x, 0, z};
    variant[0] = (uint8_t)v;
    kind.positions = positions; kind.yaw_deg = yaw; kind.count = N; kind.variant = variant;
    kind.live = N; kind.acap = N;
    kind.pos = pos; kind.yaw_live = yawv; kind.st = st; kind.tm = tm; kind.ang = ang;
    kind.tgt = tgt; kind.turn = turn; kind.vx = vx; kind.vy = vy; kind.vz = vz; kind.worlds = worlds;
    pos[0] = positions[0]; yawv[0] = yaw[0]; st[0] = SM64DS_ACTOR_IDLE; tm[0] = 0;
    sm64ds_bombhei_init(&kind);
}

int main(void) {
    for (int i = 0; i < 17; ++i) offsets[i] = (uint32_t)i;
    for (int i = 0; i < 16; ++i) indices[i] = 0;
    world = (sm64ds_collision_t){prisms, offsets, indices, 1, 4, 4, 0, 0, 0, 0u, 0, 0, 0, 0, 0};
    sm64ds_player_t mario = {.feet = {50 * O, 0, 60 * O}};
    sm64ds_actor_hit_t hit;

    /* Mario 10 units ahead of a Bob-omb facing +z: it notices and lights a
     * 300-step fuse, hops, and blows up beside him for 2 health. */
    setup(0, 50 * O, 50 * O);
    int damage_step = -1, near_blast = 0, far_blast = 0;
    for (int step = 1; step <= 320 && damage_step < 0; ++step) {
        const int32_t px = pos[0].x, pz = pos[0].z;
        memset(&hit, 0, sizeof hit);
        sm64ds_bombhei_update(&kind, &world, &mario, &hit);
        if (step == 1) {
            assert(vz[0] & 0x100);                       /* chasing */
            assert((vz[0] & 0xff) == 2);                 /* hopping */
            assert(tm[0] == 299);
            assert(vy[0] > 0);
        }
        if ((vz[0] & 0xff) == 5) {                       /* it just went off */
            damage_step = step;
            const double dx = (px - mario.feet.x) / 65536.0, dz = (pz - mario.feet.z) / 65536.0;
            const double d = sqrt(dx * dx + dz * dz);
            near_blast = d < 8.0;                        /* inside 7.5 + 3 reach, less a step */
            far_blast = d > 11.0;
        }
    }
    assert(damage_step >= 298 && damage_step <= 300);
    if (near_blast) assert(hit.damage == 2 && hit.count == 1);
    if (far_blast) assert(hit.count == 0);
    assert(st[0] == SM64DS_ACTOR_HIDDEN && (vz[0] & 0xff) == 5);
    assert(pos[0].x == 50 * O && pos[0].z == 50 * O);    /* back home */

    /* Set off in Mario's hands, it always hurts him. */
    setup(1, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 52 * O};
    mario.held_yaw = 0;
    sm64ds_bombhei_grab(&kind, &mario, 1, 0);
    for (int step = 0; step < 300; ++step) {
        memset(&hit, 0, sizeof hit);
        sm64ds_bombhei_update(&kind, &world, &mario, &hit);
        if ((vz[0] & 0xff) == 5) break;
    }
    assert(hit.damage == 2 && hit.count >= 1);
    mario.feet = (sat_vec3_t){50 * O, 0, 60 * O};

    /* Dormant until Mario is 128 units away, then walks again. */
    memset(&hit, 0, sizeof hit);
    sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    assert((vz[0] & 0xff) == 5);
    mario.feet.x = 400 * O;
    sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    assert((vz[0] & 0xff) == 0 && st[0] == SM64DS_ACTOR_IDLE && !(vz[0] & 0x100));

    /* Mario behind it: outside the 45 degree window, no notice, no fuse. */
    setup(0, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 40 * O};
    for (int step = 0; step < 100; ++step) {
        memset(&hit, 0, sizeof hit);
        sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    }
    assert(tm[0] == 0 && !(vz[0] & 0x100) && !hit.count);
    assert(pos[0].z > 50 * O);                           /* it walked ahead */

    /* Variant 1 stands still and never notices. */
    setup(1, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 60 * O};
    for (int step = 0; step < 50; ++step) {
        memset(&hit, 0, sizeof hit);
        sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    }
    assert(tm[0] == 0 && pos[0].x == 50 * O && pos[0].z == 50 * O);

    /* Grab, carry, throw: it flies, lands and goes off 4 frames later. */
    setup(1, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 52 * O};
    mario.held_yaw = 0;
    sm64ds_bombhei_grab(&kind, &mario, 1, 0);
    assert((vz[0] & 0xff) == 3 && tm[0] == 300);
    memset(&hit, 0, sizeof hit);
    sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    assert(pos[0].y == 6 * O && pos[0].z > mario.feet.z);
    sm64ds_bombhei_grab(&kind, &mario, 0, 1);
    assert((vz[0] & 0xff) == 4);
    int landed = 0;
    for (int step = 0; step < 60 && !landed; ++step) {
        memset(&hit, 0, sizeof hit);
        sm64ds_bombhei_update(&kind, &world, &mario, &hit);
        landed = tm[0] != 0 && tm[0] <= 8;
    }
    assert(landed);
    /* Stomp from above: bounce and immediate detonation (blast hurts). */
    setup(0, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 3 * O, 52 * O}; mario.velocity_y = -O;
    memset(&hit, 0, sizeof hit);
    sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    assert(hit.bounce == 1 && hit.blast_r > 0 && hit.damage == 2);
    assert(st[0] == SM64DS_ACTOR_HIDDEN);
    mario.velocity_y = 0;

    /* Punch from the front: detonation without a bounce. */
    setup(0, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 46 * O};
    mario.punching = 8; mario.punch_dx = 0; mario.punch_dz = O;
    memset(&hit, 0, sizeof hit);
    sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    assert(hit.bounce == 0 && hit.blast_r > 0 && st[0] == SM64DS_ACTOR_HIDDEN);
    mario.punching = 0;

    /* Water floor (attribute 0 marked water): contact detonates. */
    world.water_attrs = 1u;
    setup(0, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 60 * O};
    int water_boom = 0;
    for (int s = 0; s < 80 && !water_boom; ++s) {
        memset(&hit, 0, sizeof hit);
        sm64ds_bombhei_update(&kind, &world, &mario, &hit);
        if (hit.blast_r > 0) water_boom = 1;
    }
    assert(water_boom);

    /* Carried over a water floor: detonates in Mario's hands (Behavior's
     * water check covers mState 3 as well as walking bombs). */
    setup(1, 50 * O, 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 52 * O};
    mario.held_yaw = 0;
    sm64ds_bombhei_grab(&kind, &mario, 1, 0);
    assert((vz[0] & 0xff) == 3);
    memset(&hit, 0, sizeof hit);
    sm64ds_bombhei_update(&kind, &world, &mario, &hit);
    assert(hit.blast_r > 0 && hit.damage == 2 && st[0] == SM64DS_ACTOR_HIDDEN);
    world.water_attrs = 0;

    puts("bombhei ok");
    return 0;
}
