#include "intro.h"
#include <saturn/math2d.h>

#define ONE SAT_FX16_ONE
#define INTRO_DURATION_TICKS 295u

static int32_t smoothstep(uint32_t t,uint32_t duration) {
    if (duration==0u || t>=duration) return ONE;
    int32_t u=(int32_t)(((uint64_t)t*(uint64_t)ONE)/duration);
    int32_t u2=sat_fx16_mul(u,u);
    return sat_fx16_mul(u2,3*ONE-2*u);
}

static int32_t lerp(int32_t a,int32_t b,int32_t s) {
    return a+sat_fx16_mul(b-a,s);
}

static sat_vec3_t lerp_vec(sat_vec3_t a,sat_vec3_t b,int32_t s) {
    return (sat_vec3_t){lerp(a.x,b.x,s),lerp(a.y,b.y,s),lerp(a.z,b.z,s)};
}

void stage_intro_begin(stage_intro_t *intro) {
    if (!intro) return;
    *intro=(stage_intro_t){.active=1u};
}

uint8_t stage_intro_advance(stage_intro_t *intro,uint32_t elapsed_ms,uint8_t skip,
                            uint16_t lakitu_frame_count) {
    if (!intro || !intro->active) return 0u;
    if (skip && intro->ticks>8u) return 0u;
    intro->accumulator+=elapsed_ms*30u;
    while (intro->accumulator>=1000u && intro->active) {
        intro->accumulator-=1000u;
        ++intro->ticks;
        intro->lakitu_anim+=ONE/30;
        if (lakitu_frame_count!=0u &&
            intro->lakitu_anim>=((int32_t)lakitu_frame_count*ONE)/30)
            intro->lakitu_anim=0;
        if (intro->ticks>=INTRO_DURATION_TICKS) break;
    }
    return (uint8_t)(intro->active && intro->ticks<INTRO_DURATION_TICKS);
}

void stage_intro_sample(stage_intro_t *intro,const sat_vec3_t *spawn,
                        int32_t close_cam_distance,stage_intro_frame_t *frame) {
    if (!intro || !spawn || !frame) return;
    const uint32_t tick=intro->ticks;
    const int32_t sy=spawn->y;
    const sat_vec3_t p0_eye={-96*ONE,118*ONE,130*ONE};
    const sat_vec3_t p1_eye={76*ONE,98*ONE,155*ONE};
    const sat_vec3_t p2_eye={40*ONE,sy+28*ONE,205*ONE};
    const sat_vec3_t p3_eye={26*ONE,sy+26*ONE,296*ONE};
    const sat_vec3_t p4_eye={spawn->x,sy+24*ONE,spawn->z+close_cam_distance*ONE};
    const sat_vec3_t t0={0,76*ONE,-45*ONE};
    const sat_vec3_t t1={0,62*ONE,-20*ONE};
    const sat_vec3_t t2={spawn->x,sy+14*ONE,spawn->z};
    const sat_vec3_t t3={spawn->x,sy+10*ONE,spawn->z};
    const sat_vec3_t t4={spawn->x,sy+8*ONE,spawn->z};
    *frame=(stage_intro_frame_t){
        .player_feet=*spawn,
        .lakitu_anim=intro->lakitu_anim,
        .fade=tick<=18u?(int16_t)(255-((int32_t)tick*255)/18):0,
        .player_visible=(tick>=195u),
        .pipe_visible=(tick>=160u && tick<255u),
        .lakitu_visible=(tick>=95u && tick<255u),
        .player_clip=0u,
        .player_anim_time=(int32_t)(((tick%120u)*(uint32_t)ONE)/30u)
    };
    if (tick<95u) {
        int32_t s=smoothstep(tick,95u);
        frame->camera_eye=lerp_vec(p0_eye,p1_eye,s);
        frame->camera_target=lerp_vec(t0,t1,s);
    } else if (tick<185u) {
        int32_t s=smoothstep(tick-95u,90u);
        frame->camera_eye=lerp_vec(p1_eye,p2_eye,s);
        frame->camera_target=lerp_vec(t1,t2,s);
    } else if (tick<255u) {
        int32_t s=smoothstep(tick-185u,70u);
        frame->camera_eye=lerp_vec(p2_eye,p3_eye,s);
        frame->camera_target=lerp_vec(t2,t3,s);
    } else {
        int32_t s=smoothstep(tick-255u,40u);
        frame->camera_eye=lerp_vec(p3_eye,p4_eye,s);
        frame->camera_target=lerp_vec(t3,t4,s);
    }
    if (tick>=105u && (intro->sfx_flags&1u)==0u) {
        intro->sfx_flags|=1u;
        frame->play_whoosh=1u;
    }
    if (tick>=195u && (intro->sfx_flags&2u)==0u) {
        intro->sfx_flags|=2u;
        frame->play_pipe=1u;
    }
    if (frame->lakitu_visible) {
        sat_vec3_t position;
        int32_t yaw;
        if (tick<185u) {
            int32_t s=smoothstep(tick-95u,90u);
            position=lerp_vec((sat_vec3_t){-36*ONE,62*ONE,130*ONE},
                              (sat_vec3_t){-18*ONE,sy+22*ONE,242*ONE},s);
            position.x+=sat_sin_deg((int32_t)((tick*4u)%360u)*ONE)*10;
            position.y+=sat_sin_deg((int32_t)((tick*6u)%360u)*ONE)*3;
            yaw=lerp(20*ONE,55*ONE,s);
        } else {
            int32_t s=smoothstep(tick-185u,70u);
            position=lerp_vec((sat_vec3_t){-18*ONE,sy+22*ONE,242*ONE},
                              (sat_vec3_t){12*ONE,sy+36*ONE,310*ONE},s);
            yaw=lerp(55*ONE,190*ONE,s);
        }
        frame->lakitu_position=position;
        frame->lakitu_yaw=yaw;
    }
    if (frame->pipe_visible) {
        int32_t sink=0;
        if (tick>228u) sink=sat_fx16_mul(16*ONE,smoothstep(tick-228u,27u));
        frame->pipe_position=(sat_vec3_t){spawn->x,sy-ONE-sink,spawn->z};
    }
    if (tick>=195u && tick<230u) {
        uint32_t jump_tick=tick-195u;
        int32_t u=(int32_t)(((uint64_t)jump_tick*(uint64_t)ONE)/35u);
        int32_t arc=sat_fx16_mul(u,ONE-u)*72;
        int32_t rise=lerp(-6*ONE,0,smoothstep(jump_tick,12u));
        frame->player_feet.y=sy+rise+arc;
        frame->player_clip=3u;
        frame->player_anim_time=(int32_t)(((uint64_t)jump_tick*10u*(uint64_t)ONE)/(35u*30u));
    }
}
