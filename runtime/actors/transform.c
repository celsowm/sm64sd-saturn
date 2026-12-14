#include "transform.h"
#include <saturn/skin3d.h>
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE

void sm64ds_actor_transform(const sm64ds_player_t *player, int facing,
                            int32_t idle_ground_y, sat_mat4_t *world) {
    sat_model_transform3d_t transform;
    sat_model_transform3d_identity(&transform);
    /* The imported BMD skin is twice the gameplay-space height in the
     * DS reference. Keep the actor on the KCL floor after correcting it. */
    transform.scale=(sat_vec3_t){ONE/2,ONE/2,ONE/2};
    transform.position=player->feet;
    transform.position.y-=sat_fx16_mul(idle_ground_y,transform.scale.y);
    transform.rotation_deg.y=facing*ONE;
    if(player->swimming) {
        /* St_Swim's body pitch: 6/10 of the nose-up angle, 10/8 nose down. */
        int32_t pitch=player->pitch<0?player->pitch*6/10:player->pitch*10/8;
        transform.rotation_deg.x=pitch*360;
    }
    SAT_PANIC_IF_ERROR(sat_model_transform3d_matrix(&transform,world));
    if(player->swimming&&transform.rotation_deg.x) {
        /* Pitch the swimmer about mid-body, not the feet, so a tilted
         * Mario does not swing up out of the water. The local Y axis in the
         * matrix is scaled by ONE/2, hence the doubling. */
        const int32_t half=6*ONE;
        world->m[3]-=sat_fx16_mul(half,world->m[1]*2);
        world->m[7]+=half-sat_fx16_mul(half,world->m[5]*2);
        world->m[11]-=sat_fx16_mul(half,world->m[9]*2);
    }
}
