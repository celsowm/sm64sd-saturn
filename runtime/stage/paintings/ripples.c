#include "ripples.h"
#include "../../render/background.h"

#include <saturn/app.h>
#include <saturn/math2d.h>
#include <saturn/math3d.h>

#define ONE SAT_FX16_ONE
#define RIPPLE_TRIGGER (12*ONE)
#define RIPPLE_GRID_MAX 8u

static int32_t ripple_height(const stage_ripple_wave_t *wave,
                             const stage_ripple_state_t *state,
                             int32_t distance) {
    const int32_t elapsed=(int32_t)wave->duration-state->timer;
    int32_t frames=65535/wave->phase_step;
    if (frames<1) frames=1;
    const int32_t speed=wave->wavelength/frames;
    if (distance>speed*elapsed) return 0;
    const int32_t phase=(int32_t)(((int64_t)distance*65536)/wave->wavelength)-state->phase;
    const int32_t amplitude=wave->amplitude-
        (wave->amplitude/(int32_t)wave->duration)*elapsed;
    int32_t falloff=amplitude-(int32_t)(((int64_t)amplitude*distance)/wave->radius);
    if (falloff<0) falloff=0;
    return sat_fx16_mul(sat_sin16((uint16_t)phase),falloff);
}

void stage_ripples_update(const stage_paintings_data_t *data,
                          stage_paintings_state_t *state,
                          const sat_vec3_t *player_feet) {
    if (!data->ripple_count || data->ripple_grid<2u ||
        data->ripple_grid>RIPPLE_GRID_MAX ||
        !state->ripples || !data->ripple_paintings || !data->ripple_waves)
        return;

    if (!state->ripples_ready) {
        for (uint8_t r=0;r<data->ripple_count;++r) state->ripples[r].armed=1u;
        state->ripples_ready=1u;
    }
    const sat_vec3_t probe={player_feet->x,player_feet->y+6*ONE,player_feet->z};
    for (uint8_t r=0;r<data->ripple_count;++r) {
        const uint8_t painting=data->ripple_paintings[r];
        if (painting>=data->painting_count) continue;
        const sat_quad3_t *q=&data->paintings[painting];
        const sat_vec3_t tl=q->v[0],tr=q->v[1],bl=q->v[3];
        const sat_vec3_t uvec={tr.x-tl.x,tr.y-tl.y,tr.z-tl.z};
        const sat_vec3_t vvec={bl.x-tl.x,bl.y-tl.y,bl.z-tl.z};
        const sat_vec3_t delta={probe.x-tl.x,probe.y-tl.y,probe.z-tl.z};
        const int32_t uu=sat_fx16_mul(uvec.x,uvec.x)+sat_fx16_mul(uvec.y,uvec.y)+sat_fx16_mul(uvec.z,uvec.z);
        const int32_t vv=sat_fx16_mul(vvec.x,vvec.x)+sat_fx16_mul(vvec.y,vvec.y)+sat_fx16_mul(vvec.z,vvec.z);
        if (uu<=0 || vv<=0) continue;
        const int32_t u_norm=sat_fx16_div(sat_fx16_mul(delta.x,uvec.x)+
            sat_fx16_mul(delta.y,uvec.y)+sat_fx16_mul(delta.z,uvec.z),uu);
        const int32_t v_norm=sat_fx16_div(sat_fx16_mul(delta.x,vvec.x)+
            sat_fx16_mul(delta.y,vvec.y)+sat_fx16_mul(delta.z,vvec.z),vv);
        sat_vec3_t normal;
        sat_vec3_cross(&normal,&vvec,&uvec);
        sat_vec3_normalize(&normal,&normal);
        const int32_t distance_from_plane=sat_fx16_mul(delta.x,normal.x)+
            sat_fx16_mul(delta.y,normal.y)+sat_fx16_mul(delta.z,normal.z);
        const int32_t margin=ONE/4;
        const int in_bounds=u_norm>=-margin && u_norm<=ONE+margin &&
            v_norm>=-margin && v_norm<=ONE+margin;
        const int near=in_bounds && distance_from_plane>-ONE &&
            distance_from_plane<RIPPLE_TRIGGER;
        stage_ripple_state_t *ripple=&state->ripples[r];
        if (!near) ripple->armed=1u;
        else if (ripple->armed && ripple->timer==0) {
            const int32_t cu=u_norm<0?0:(u_norm>ONE?ONE:u_norm);
            const int32_t cv=v_norm<0?0:(v_norm>ONE?ONE:v_norm);
            ripple->origin_u=sat_fx16_mul(cu,sat_fx16_sqrt(uu));
            ripple->origin_v=sat_fx16_mul(cv,sat_fx16_sqrt(vv));
            ripple->phase=0;
            ripple->timer=data->ripple_waves[r].duration;
            ripple->armed=0u;
        }
        if (ripple->timer>0) --ripple->timer;
    }
}

void stage_ripples_draw(const stage_paintings_data_t *data,
                        stage_paintings_state_t *state,
                        sat_scene_t *scene,uint32_t ripple,
                        const sat_quad3_t *quad) {
    const stage_ripple_wave_t *wave=&data->ripple_waves[ripple];
    stage_ripple_state_t *r=&state->ripples[ripple];
    const sat_vec3_t tl=quad->v[0],tr=quad->v[1],bl=quad->v[3];
    const sat_vec3_t uvec={tr.x-tl.x,tr.y-tl.y,tr.z-tl.z};
    const sat_vec3_t vvec={bl.x-tl.x,bl.y-tl.y,bl.z-tl.z};
    const int32_t uu=sat_fx16_mul(uvec.x,uvec.x)+sat_fx16_mul(uvec.y,uvec.y)+sat_fx16_mul(uvec.z,uvec.z);
    const int32_t vv=sat_fx16_mul(vvec.x,vvec.x)+sat_fx16_mul(vvec.y,vvec.y)+sat_fx16_mul(vvec.z,vvec.z);
    const int32_t width=sat_fx16_sqrt(uu),height=sat_fx16_sqrt(vv);
    sat_vec3_t normal;
    sat_vec3_cross(&normal,&vvec,&uvec);
    sat_vec3_normalize(&normal,&normal);

    sat_vec3_t points[RIPPLE_GRID_MAX][RIPPLE_GRID_MAX];
    for (uint8_t gy=0;gy<data->ripple_grid;++gy) {
        const int32_t vf=(int32_t)(((int64_t)ONE*gy)/(data->ripple_grid-1u));
        const int32_t v_pos=sat_fx16_mul(height,vf);
        for (uint8_t gx=0;gx<data->ripple_grid;++gx) {
            const int32_t uf=(int32_t)(((int64_t)ONE*gx)/(data->ripple_grid-1u));
            const int32_t u_pos=sat_fx16_mul(width,uf);
            const int32_t dx=u_pos-r->origin_u,dy=v_pos-r->origin_v;
            const int32_t distance=sat_fx16_sqrt(sat_fx16_mul(dx,dx)+sat_fx16_mul(dy,dy));
            const int32_t offset=ripple_height(wave,r,distance);
            sat_vec3_t *p=&points[gy][gx];
            p->x=tl.x+sat_fx16_mul(uvec.x,uf)+sat_fx16_mul(vvec.x,vf)+sat_fx16_mul(normal.x,offset);
            p->y=tl.y+sat_fx16_mul(uvec.y,uf)+sat_fx16_mul(vvec.y,vf)+sat_fx16_mul(normal.y,offset);
            p->z=tl.z+sat_fx16_mul(uvec.z,uf)+sat_fx16_mul(vvec.z,vf)+sat_fx16_mul(normal.z,offset);
        }
    }
    for (uint8_t gy=0;gy+1u<data->ripple_grid;++gy) {
        for (uint8_t gx=0;gx+1u<data->ripple_grid;++gx) {
            const uint16_t tile=data->ripple_tiles[ripple*data->ripple_cells+
                gy*data->ripple_grid+gx];
            const sat_quad3_t cell={.v={points[gy][gx],points[gy][gx+1u],
                points[gy+1u][gx+1u],points[gy+1u][gx]}};
            SAT_PANIC_IF_ERROR(sat_scene_submit_quad(scene,&cell,
                &data->painting_materials[tile],SM64DS_ACTOR_PASS));
        }
    }
    r->phase=(uint16_t)(r->phase+wave->phase_step);
}
