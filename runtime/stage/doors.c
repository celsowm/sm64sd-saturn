#include "doors.h"
#include <saturn/math2d.h>
#include <saturn/math3d.h>

#define ONE SAT_FX16_ONE

void stage_pass_doors_apply(const sat_vec3_t *positions,
                            const int16_t *yaw_degrees,
                            uint8_t count,
                            sm64ds_player_t *player,
                            const sm64ds_collision_t *collision,
                            uint32_t wall_hits_before,
                            int *facing_degrees) {
    if (!positions || !yaw_degrees || !count || !player ||
        !collision || !facing_degrees || player->swimming || player->dead ||
        player->climbing || !player->grounded ||
        player->wall_hits==wall_hits_before) return;
    for (uint32_t i=0;i<count;++i) {
        const sat_vec3_t d=positions[i];
        const int deg=yaw_degrees[i];
        const int32_t s=sat_sin_deg(deg*ONE),c=sat_cos_deg(deg*ONE);
        const int32_t rx=player->feet.x-d.x,rz=player->feet.z-d.z;
        const int32_t a=sat_fx16_mul(rx,s)+sat_fx16_mul(rz,c);
        const int32_t t=sat_fx16_mul(rx,c)-sat_fx16_mul(rz,s);
        const int32_t dy=player->feet.y-d.y;
        if(a>=9*ONE||a<=-9*ONE||t>=12*ONE||t<=-12*ONE||dy>=16*ONE||dy<=-16*ONE) continue;
        const int32_t out=a<0?13*ONE:-13*ONE;
        /* Try the two sides of the door leaf, then the point Mario entered. */
        const int32_t lateral[3]={(ONE*48)/10,-(ONE*48)/10,t};
        for(int k=0;k<3;++k) {
            const int32_t nx=d.x+sat_fx16_mul(out,s)+sat_fx16_mul(lateral[k],c);
            const int32_t nz=d.z+sat_fx16_mul(out,c)-sat_fx16_mul(lateral[k],s);
            int32_t fy=0;
            if(!sm64ds_floor(collision,nx,nz,player->feet.y+8*ONE,&fy)) continue;
            if(fy>player->feet.y+8*ONE||fy<player->feet.y-8*ONE) continue;
            player->feet=(sat_vec3_t){nx,fy,nz};
            player->velocity_y=0;
            player->grounded=1;
            *facing_degrees=(deg+(a<0?0:180))%360;
            return;
        }
    }
}
