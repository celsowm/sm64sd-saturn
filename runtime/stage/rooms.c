#include "rooms.h"
#include <limits.h>
#include <saturn/math3d.h>

#define ONE SAT_FX16_ONE

void stage_rooms_reset(stage_rooms_state_t *state) {
    if (!state) return;
    state->current=0;
    state->visible_mask=1u;
    state->visible_count=1u;
}

void stage_rooms_update(stage_rooms_state_t *state,
                        const stage_rooms_data_t *rooms,
                        const sat_vec3_t *feet,
                        uint8_t grounded,
                        const sat_vec3_t *eye,
                        const sat_vec3_t *target) {
    if (!state || !rooms || !feet || !eye || !target ||
        !rooms->count || rooms->count>32u || !rooms->minimum || !rooms->maximum)
        return;

    const int32_t px=feet->x,py=feet->y+6*ONE,pz=feet->z;
    const int32_t pad=4*ONE;
    int best=-1;
    int32_t best_floor=INT32_MIN;
    int64_t best_vol=INT64_MAX;
    for (uint8_t r=0;r<rooms->count;++r) {
        const sat_vec3_t lo=rooms->minimum[r],hi=rooms->maximum[r];
        if (px>=lo.x && px<=hi.x && py>=lo.y && py<=hi.y && pz>=lo.z && pz<=hi.z) {
            int64_t dx=(int64_t)(hi.x-lo.x)>>12;
            int64_t dy=(int64_t)(hi.y-lo.y)>>12;
            int64_t dz=(int64_t)(hi.z-lo.z)>>12;
            int64_t volume=dx*dy*dz;
            /* Overlapping room bounds are common at floors above corridors.
             * Prefer the room whose lower boundary is closest to the player,
             * then use volume as a stable tie-breaker. */
            if (lo.y>best_floor || (lo.y==best_floor && volume<best_vol)) {
                best_floor=lo.y;best_vol=volume;best=(int)r;
            }
        }
    }
    if (best>=0) {
        state->current=(uint8_t)best;
    } else {
        const uint8_t current=state->current;
        if (current>=rooms->count ||
            px<rooms->minimum[current].x-pad || px>rooms->maximum[current].x+pad ||
            py<rooms->minimum[current].y-pad || py>rooms->maximum[current].y+pad ||
            pz<rooms->minimum[current].z-pad || pz>rooms->maximum[current].z+pad) {
            int64_t best_d2=INT64_MAX;
            for (uint8_t r=0;r<rooms->count;++r) {
                const sat_vec3_t lo=rooms->minimum[r],hi=rooms->maximum[r];
                int32_t cx=px<lo.x?lo.x:(px>hi.x?hi.x:px);
                int32_t cy=py<lo.y?lo.y:(py>hi.y?hi.y:py);
                int32_t cz=pz<lo.z?lo.z:(pz>hi.z?hi.z:pz);
                int64_t dx=(px-cx)>>8,dy=(py-cy)>>8,dz=(pz-cz)>>8;
                int64_t d2=dx*dx+dy*dy+dz*dz;
                if (d2<best_d2) { best_d2=d2;state->current=r; }
            }
        }
    }

    const uint8_t current=state->current;
    uint32_t mask=1u<<current;
    sat_vec3_t forward={target->x-eye->x,0,target->z-eye->z};
    sat_vec3_normalize(&forward,&forward);
    const sat_vec3_t right={-forward.z,0,forward.x};
    uint8_t drawn=1u;
    if (rooms->portal_count && rooms->portal_position &&
        rooms->portal_room_a && rooms->portal_room_b) {
        const int32_t max_reach=96*ONE;
        const int32_t portal_y=feet->y+8*ONE;
        const int32_t max_dy=grounded?(10*ONE):(18*ONE);
        for (uint8_t p=0;p<rooms->portal_count;++p) {
            const uint8_t a=rooms->portal_room_a[p],b=rooms->portal_room_b[p];
            uint8_t other;
            if (a==current) other=b;
            else if (b==current) other=a;
            else continue;
            if (other>=rooms->count || (mask&(1u<<other))) continue;
            const sat_vec3_t pos=rooms->portal_position[p];
            int32_t dx=sat_fx16_abs(px-pos.x),dy=sat_fx16_abs(portal_y-pos.y);
            int32_t dz=sat_fx16_abs(pz-pos.z);
            if (dy>max_dy) continue;
            int open=0;
            if (dx<=24*ONE && dz<=24*ONE) open=1;
            else if (dx<=max_reach && dz<=max_reach) {
                int32_t vx=pos.x-eye->x,vz=pos.z-eye->z;
                int32_t depth=sat_fx16_mul(vx,forward.x)+sat_fx16_mul(vz,forward.z);
                int32_t lateral=sat_fx16_mul(vx,right.x)+sat_fx16_mul(vz,right.z);
                int32_t cone=(depth>0?(depth*7)/8:0)+22*ONE;
                if (depth>-12*ONE && sat_fx16_abs(lateral)<=cone) open=1;
            }
            if (open) { mask|=1u<<other;++drawn; }
        }
    } else if (rooms->adjacent) {
        const uint8_t adjacent=rooms->adjacent[current];
        for (uint8_t r=0;r<rooms->count;++r) {
            if (r==current || !(adjacent&(1u<<r))) continue;
            const sat_vec3_t lo=rooms->minimum[r],hi=rooms->maximum[r];
            int32_t cx=px<lo.x?lo.x:(px>hi.x?hi.x:px);
            int32_t cy=py<lo.y?lo.y:(py>hi.y?hi.y:py);
            int32_t cz=pz<lo.z?lo.z:(pz>hi.z?hi.z:pz);
            int32_t dx=sat_fx16_abs(px-cx),dy=sat_fx16_abs(py-cy),dz=sat_fx16_abs(pz-cz);
            if (dx>112*ONE || dy>64*ONE || dz>112*ONE) continue;
            int32_t max_depth=INT32_MIN,min_lat=INT32_MAX,max_lat=INT32_MIN;
            const int32_t xs[2]={lo.x,hi.x},zs[2]={lo.z,hi.z};
            for (int ix=0;ix<2;++ix) for (int iz=0;iz<2;++iz) {
                int32_t vx=xs[ix]-eye->x,vz=zs[iz]-eye->z;
                int32_t depth=sat_fx16_mul(vx,forward.x)+sat_fx16_mul(vz,forward.z);
                int32_t lateral=sat_fx16_mul(vx,right.x)+sat_fx16_mul(vz,right.z);
                if (depth>max_depth) max_depth=depth;
                if (lateral<min_lat) min_lat=lateral;
                if (lateral>max_lat) max_lat=lateral;
            }
            if (max_depth<0) continue;
            int32_t cone=(max_depth*3)/4+24*ONE;
            if (max_lat<-cone || min_lat>cone) continue;
            mask|=1u<<r;++drawn;
        }
    }
    state->visible_mask=mask;
    state->visible_count=drawn;
}
