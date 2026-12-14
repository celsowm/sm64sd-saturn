#include "system.h"
#include <saturn/core.h>

static int is_kind(const char *name,const char *expected) {
    if (!name) return 0;
    while (*name && *expected && *name==*expected) { ++name; ++expected; }
    return *name==*expected;
}

sat_result_t sm64ds_actor_system_init(sm64ds_actor_kind_t *const *kinds,
                                      uint32_t count) {
    if (!kinds && count) return SAT_ERR_INVALID_ARG;
    for (uint32_t i=0;i<count;++i) {
        if (!kinds[i]) return SAT_ERR_INVALID_ARG;
        const sat_result_t result=sm64ds_actor_kind_init(kinds[i]);
        if (result!=SAT_OK) return result;
    }
    return SAT_OK;
}

void sm64ds_actor_system_step(sm64ds_actor_kind_t *const *kinds, uint32_t count,
                              const sm64ds_collision_t *collision,
                              const sm64ds_player_t *player,
                              uint8_t grab, uint8_t throw,
                              sm64ds_actor_hit_t *hit) {
    if (!kinds || !collision || !player || !hit) return;
    for (uint32_t i=0;i<count;++i) {
        sm64ds_actor_kind_update(kinds[i],collision,player,hit);
        (void)sm64ds_actor_grab(kinds[i],player,grab,throw,hit);
    }
}

void sm64ds_actor_system_draw(sm64ds_actor_kind_t *const *kinds, uint32_t count,
                              sat_scene_t *scene, const sat_vec3_t *eye,
                              const sat_vec3_t *target, const sat_vec3_t *player_feet,
                              uint32_t face_limit, uint32_t visible_areas,
                              uint16_t *signs_drawn, uint16_t *toads_drawn,
                              uint16_t *doors_drawn) {
    if (signs_drawn) *signs_drawn=0;
    if (toads_drawn) *toads_drawn=0;
    if (doors_drawn) *doors_drawn=0;
    if (!kinds || !scene || !eye || !target || !player_feet) return;
    sat_vec3_t forward={target->x-eye->x,0,target->z-eye->z};
    sat_vec3_normalize(&forward,&forward);
    if (!forward.x && !forward.z) return;
    const sat_vec3_t right={-forward.z,0,forward.x};
    sat_vec3_t view={target->x-eye->x,target->y-eye->y,target->z-eye->z};
    sat_vec3_normalize(&view,&view);
    for (uint32_t i=0;i<count;++i) {
        sm64ds_actor_kind_t *kind=kinds[i];
        SAT_PANIC_IF_ERROR(sm64ds_actor_kind_submit(kind,scene,eye,&forward,&right,
            face_limit,player_feet,12u,&view,visible_areas));
        if (signs_drawn && is_kind(kind->name,"tatefuda"))
            *signs_drawn=(uint16_t)(*signs_drawn+kind->drawn);
        if (toads_drawn && is_kind(kind->name,"kinopio"))
            *toads_drawn=(uint16_t)(*toads_drawn+kind->drawn);
        if (doors_drawn && is_kind(kind->name,"level_door"))
            *doors_drawn=(uint16_t)(*doors_drawn+kind->drawn);
    }
}
