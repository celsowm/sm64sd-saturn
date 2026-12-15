/* Host test for the sim-level boss grab wiring (simulation.c):
 * an A edge that does not become a jump (mid-air press, as fed by the
 * pad in game) must grab the king from behind in CHASE through
 * stage_simulation_step -> actor system -> boss grab. */
#include "actors/actor.h"
#include "actors/behaviors/behaviors.h"
#include "stage/simulation.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define O 65536

sm64ds_actor_kind_t actor_kind_bombhei;
sm64ds_actor_kind_t actor_kind_coin;
void sm64ds_actor_behavior_update_wanwan(sm64ds_actor_kind_t* k, const sm64ds_collision_t* c,
                                         const sm64ds_player_t* p, sm64ds_actor_hit_t* h) {
    (void)k; (void)c; (void)p; (void)h;
}
void sm64ds_actor_behavior_update_ironball(sm64ds_actor_kind_t* k, const sm64ds_collision_t* c,
                                           const sm64ds_player_t* p, sm64ds_actor_hit_t* h) {
    (void)k; (void)c; (void)p; (void)h;
}
sat_result_t sm64ds_actor_kind_init(sm64ds_actor_kind_t* k) { (void)k; return 0; }
sat_result_t sm64ds_actor_kind_submit(sm64ds_actor_kind_t* kind, sat_scene_t* scene,
                                      const sat_vec3_t* eye, const sat_vec3_t* fwd,
                                      const sat_vec3_t* right, uint32_t face_limit,
                                      const sat_vec3_t* player_feet, uint16_t player_height,
                                      const sat_vec3_t* view, uint32_t visible_areas) {
    (void)kind; (void)scene; (void)eye; (void)fwd; (void)right; (void)face_limit;
    (void)player_feet; (void)player_height; (void)view; (void)visible_areas;
    return 0;
}

void stage_pass_doors_apply(const sat_vec3_t* p, const int16_t* y, uint8_t c,
                            sm64ds_player_t* player, const sm64ds_collision_t* col,
                            uint32_t before, int* facing) {
    (void)p; (void)y; (void)c; (void)player; (void)col; (void)before; (void)facing;
}
const int16_t camera_offsets[8] = {0, 45, -45, 90, -90, 135, -135, 180};
void camera_controller_follow(camera_controller_t* c, const sm64ds_player_t* p,
                              int facing, int moving) {
    (void)c; (void)p; (void)facing; (void)moving;
}

static const sm64ds_prism_t flat_prisms[] = {
    {.origin = {0, 0, 0}, .normal = {0, O, 0}, .edges = {{-O, 0, 0}, {0, 0, -O}, {O, 0, O}},
     .min = {0, 0, 0}, .max = {128 * O, 0, 128 * O}, .extent = 128 * O},
};
static sm64ds_collision_t world;
static uint32_t offsets[17];
static uint16_t indices[16];

enum { N = 4 };
static sat_vec3_t positions[N];
static const int16_t yaw0[N] = {0};
static sat_vec3_t pos[N];
static int16_t yawv[N];
static uint8_t st[N];
static uint16_t tm[N], ang[N], tgt[N], turn[N];
static int32_t vx[N], vy[N], vz[N];
static sat_mat4_t worlds[N];
static sm64ds_actor_kind_t kind;
static sm64ds_actor_kind_t* kind_list[1];
static stage_desc_t stage_desc;

int main(void) {
    for (int i = 0; i < 17; ++i) offsets[i] = (uint32_t)i;
    world = (sm64ds_collision_t){flat_prisms, offsets, indices, 1, 4, 4, 0, 0, 0, 0u, 0, 0, 0, 0, 0};

    memset(&kind, 0, sizeof kind);
    positions[0] = (sat_vec3_t){50 * O, 0, 50 * O};
    kind.positions = positions; kind.yaw_deg = yaw0; kind.count = 1;
    kind.acap = 1; kind.live = 1;
    kind.pos = pos; kind.yaw_live = yawv; kind.st = st; kind.tm = tm; kind.ang = ang;
    kind.tgt = tgt; kind.turn = turn; kind.vx = vx; kind.vy = vy; kind.vz = vz;
    kind.worlds = worlds;
    kind.behavior = SM64DS_ACTOR_BOSS;
    kind.hp = 3; kind.top = 20 * O; kind.radius = 10 * O;
    pos[0] = positions[0]; st[0] = SM64DS_ACTOR_IDLE;
    sm64ds_boss_init(&kind);
    vz[0] = 3;              /* CHASE */
    vx[0] = 15360;
    ang[0] = tgt[0] = 16384;    /* facing east (+X, azimuth 90) */

    memset(&stage_desc, 0, sizeof stage_desc);
    kind_list[0] = &kind;
    stage_desc.actors = kind_list;
    stage_desc.actor_count = 1;

    sm64ds_player_t player = {0};
    player.feet = (sat_vec3_t){39 * O, 2 * O, 61 * O};   /* SW of boss, airborne */
    player.grounded = 0; player.velocity_y = 0;
    player.max_health = 8; player.health = 8;
    player.yaw = 16384;
    int facing = 90;
    uint16_t clip = 3;
    int32_t anim_time = 0;
    uint8_t stars = 0;
    uint32_t star_bits = 0;
    uint8_t boss_defeated = 0;
    camera_controller_t camera = {0};
    camera.heading_yaw = 90; camera.yaw_view = 90;
    stage_simulation_t sim = {0};
    sim.player = &player; sim.collision = &world; sim.controller = &camera;
    sim.stage = &stage_desc; sim.facing = &facing; sim.clip = &clip;
    sim.anim_time = &anim_time; sim.stars = &stars; sim.star_bits = &star_bits;
    sim.boss_defeated = &boss_defeated;

    /* Long-range distances saturate instead of wrapping small. */
    assert(sm64ds_actor_dist_xyz(238 * O, -100 * O, 10 * O) > 150 * O);
    assert(sm64ds_actor_dist_xyz(300 * O, 0, 0) > 128 * O);
    assert(sm64ds_actor_dist_xyz(10 * O, 0, 10 * O) == (3620 << 8));

    sat_pad_state_t pad = {0};
    pad.pressed = SAT_PAD_A;    /* mid-air A edge: grab intent */
    stage_simulation_step(&sim, &pad, 0);
    assert((vz[0] & 0x1F) == 4);            /* BK_HELD */
    assert(sm64ds_actor_held(&kind));

    /* Throw: X edge with jump pending (A edge same step). */
    pad.pressed = SAT_PAD_X;
    stage_simulation_step(&sim, &pad, 1);
    assert((vz[0] & 0x1F) == 5);            /* BK_THROWN */
    puts("simgrab ok");
    return 0;
}
