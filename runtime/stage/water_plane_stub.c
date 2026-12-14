#include "water_plane.h"

void stage_water_init(void) {}

uint16_t stage_water_draw(const stage_water_data_t *water,sat_scene_t *scene,
                          const sat_camera3d_t *camera,uint32_t ticks,uint16_t pass) {
    (void)water;
    (void)scene;
    (void)camera;
    (void)ticks;
    (void)pass;
    return 0u;
}

uint16_t stage_water_terrain_capacity(uint16_t capacity) { return capacity; }

void stage_water_split_actor(const stage_water_data_t *water,
                             const sat_camera3d_t *camera,
                             sat_scene3d_instance_t *body,
                             sat_scene3d_instance_t *head) {
    (void)water;
    (void)camera;
    (void)body;
    (void)head;
}
