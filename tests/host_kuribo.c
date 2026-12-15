/* Host test of the Goomba (runtime/actors/behaviors/kuribo.c) and Bob-omb
 * Buddy (runtime/actors/behaviors/red_bombhei.c) ports on a flat floor.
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
static sat_vec3_t pos[N];
static int16_t yawv[N];
static uint8_t st[N];
static uint16_t tm[N], ang[N], tgt[N], turn[N];
static int32_t vx[N], vy[N], vz[N];
static sat_mat4_t worlds[N];
static sm64ds_actor_kind_t kind;

static void setup(int32_t x, int32_t z, int kuribo) {
    memset(&kind, 0, sizeof kind);
    positions[0] = (sat_vec3_t){x, 0, z};
    kind.positions = positions; kind.yaw_deg = yaw; kind.count = N;
    kind.pos = pos; kind.yaw_live = yawv; kind.st = st; kind.tm = tm; kind.ang = ang;
    kind.tgt = tgt; kind.turn = turn; kind.vx = vx; kind.vy = vy; kind.vz = vz; kind.worlds = worlds;
    pos[0] = positions[0]; yawv[0] = yaw[0]; st[0] = SM64DS_ACTOR_IDLE; tm[0] = 0;
    if (kuribo) sm64ds_kuribo_init(&kind); else sm64ds_red_bombhei_init(&kind);
}

static void step(sm64ds_player_t* mario, sm64ds_actor_hit_t* hit, int kuribo) {
    memset(hit, 0, sizeof *hit);
    if (kuribo) sm64ds_kuribo_update(&kind, &world, mario, hit);
    else sm64ds_red_bombhei_update(&kind, &world, mario, hit);
}

int main(void) {
    for (int i = 0; i < 17; ++i) offsets[i] = (uint32_t)i;
    for (int i = 0; i < 16; ++i) indices[i] = 0;
    world = (sm64ds_collision_t){prisms, offsets, indices, 1, 4, 4, 0, 0, 0, 0u, 0, 0, 0, 0, 0};
    sm64ds_player_t mario = {.feet = {50 * O, 0, 140 * O}};
    sm64ds_actor_hit_t hit;

    /* Wander: player too far from home to target (90 > 64 units), inside
     * the far gate: it walks its spawn heading straight. */
    setup(50 * O, 50 * O, 1);
    for (int s = 0; s < 40; ++s) step(&mario, &hit, 1);
    assert(pos[0].x == 50 * O);
    assert(pos[0].z > 52 * O && pos[0].y == 0);
    assert((vz[0] & 0xF) == 0);                          /* STATE_WALK */

    /* Chase: player 10 units ahead inside the 32-unit chase radius: hop
     * first (BeginJump), land, then run after him. */
    setup(50 * O, 50 * O, 1);
    mario.feet = (sat_vec3_t){50 * O, 0, 60 * O}; mario.velocity_y = 0;
    step(&mario, &hit, 1);
    assert((vz[0] & 0xF) == 2 && vy[0] > 0 && vx[0] == 0);   /* STATE_JUMP */
    for (int s = 0; s < 140; ++s) step(&mario, &hit, 1);
    assert(pos[0].z > 53 * O);                          /* ran after Mario */
    assert(st[0] != SM64DS_ACTOR_DEAD);

    /* Stomp from above: bounce, Goomba dies. */
    setup(50 * O, 50 * O, 1);
    mario.feet = (sat_vec3_t){50 * O, 2 * O, 53 * O}; mario.velocity_y = -O;
    step(&mario, &hit, 1);
    assert(hit.bounce == 1 && st[0] == SM64DS_ACTOR_DEAD);
    mario.velocity_y = 0;

    /* Side touch in STATE_WALK: hurt 1 and hop away, Goomba survives. */
    setup(50 * O, 50 * O, 1);
    mario.feet = (sat_vec3_t){50 * O, 0, 55 * O};
    step(&mario, &hit, 1);
    assert(hit.count == 1 && hit.damage == 1);
    assert(st[0] != SM64DS_ACTOR_DEAD && (vz[0] & 0xF) == 2);   /* hopped off */

    /* Ledge: the fixture triangle's hypotenuse crosses z = 128 - x, so at
     * x = 20 the floor ends at z = 108. Facing it, the Goomba turns around
     * and never leaves the floor. */
    setup(20 * O, 100 * O, 1);
    mario.feet = (sat_vec3_t){20 * O, 0, 20 * O};
    for (int s = 0; s < 400; ++s) {
        step(&mario, &hit, 1);
        assert(pos[0].y == 0 && pos[0].z <= 112 * O && pos[0].x >= 0 && pos[0].x <= 64 * O);
    }
    assert(pos[0].z < 100 * O);                         /* walked back from the edge */

    /* Far player: deactivated home (1500 DS units gate). */
    setup(50 * O, 50 * O, 1);
    pos[0].z = 120 * O;
    mario.feet = (sat_vec3_t){400 * O, 0, 400 * O};
    step(&mario, &hit, 1);
    assert(pos[0].x == 50 * O && pos[0].z == 50 * O);
    mario.feet = (sat_vec3_t){50 * O, 0, 60 * O};

    /* Bob-omb Buddy: stands still, turns to face the player, never hurts. */
    setup(50 * O, 50 * O, 0);
    mario.feet = (sat_vec3_t){60 * O, 0, 50 * O};
    for (int s = 0; s < 160; ++s) step(&mario, &hit, 0);
    int32_t adiff = (int32_t)ang[0] - 0x4000;
    if (adiff < 0) adiff = -adiff;
    assert(adiff < 0x200);                              /* facing +x */
    assert(pos[0].x == 50 * O && pos[0].z == 50 * O && !hit.count);
    mario.feet = (sat_vec3_t){50 * O, 0, 50 * O};       /* standing inside it */
    step(&mario, &hit, 0);
    assert(hit.count == 0 && hit.damage == 0);

    /* Punch from the front: death without a bounce. */
    setup(50 * O, 50 * O, 1);
    mario.feet = (sat_vec3_t){50 * O, 0, 46 * O};
    mario.velocity_y = 0;
    mario.punching = 8; mario.punch_dx = 0; mario.punch_dz = O;
    memset(&hit, 0, sizeof hit);
    sm64ds_kuribo_update(&kind, &world, &mario, &hit);
    assert(st[0] == SM64DS_ACTOR_DEAD && !hit.bounce);
    mario.punching = 0;

    puts("kuribo ok");
    return 0;
}
