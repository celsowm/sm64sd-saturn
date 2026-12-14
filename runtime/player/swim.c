#include "player.h"
#include "../world/collision_internal.h"
#define ONE 65536
#define STEP (2*ONE)
static int32_t mul(int32_t a,int32_t b) { return (int32_t)(((int64_t)a*b)/ONE); }
static int32_t approach(int32_t v,int32_t target,int32_t step) { if(v<target){v+=step;if(v>target)v=target;}else if(v>target){v-=step;if(v<target)v=target;}return v;}
#define SWIM_FLOAT (ONE*512/100)      /* 80: the feet under the surface when floating */
#define SWIM_EXIT (ONE*64/10)         /* 100: a surface this far under the feet ends it */
#define SWIM_DEEP (ONE*384/100)       /* 60 under the float: holding breath */
#define SWIM_DRIFT_DEPTH (32*ONE)     /* 500 under the float: rising turns to sinking */
#define SWIM_GROUND_EXIT (ONE*64/100) /* 10: standing this far over the float walks out */
#define SWIM_RISE 0x1200              /* 0x1800: drift toward the surface */
#define SWIM_SINK 0x1800              /* 0x2000: drift down, deep */
#define SWIM_STROKE 0xc000            /* 0x10000: stroke speed */
#define SWIM_HOLD 0x9000              /* 0xc000: speed while the stroke is held */
#define SWIM_ENTRY_MAX (ONE*3/2)      /* fastest dive into the water */
#define SWIM_AIR_STEPS 480u           /* 240 frames deep per health point */
#define SWIM_HEAL_STEPS 30u           /* 15 frames at the surface per health point */
/* sin over a quarter turn of the DS 0x10000-per-turn angle, in 16.16. */
static const int32_t quarter_sin[65]={
    0,1608,3216,4821,6424,8022,9616,11204,12785,
    14359,15924,17479,19024,20557,22078,23586,25080,26558,
    28020,29466,30893,32303,33692,35062,36410,37736,39040,
    40320,41576,42806,44011,45190,46341,47464,48559,49624,
    50660,51665,52639,53581,54491,55368,56212,57022,57798,
    58538,59244,59914,60547,61145,61705,62228,62714,63162,
    63572,63944,64277,64571,64827,65043,65220,65358,65457,
    65516,65536};
static int32_t angle_sin(uint16_t a) {
    uint16_t q=(uint16_t)(a&0x3fffu);
    if(a&0x4000u) q=(uint16_t)(0x4000u-q);
    uint32_t i=q>>8u,f=q&0xffu;
    int32_t v=quarter_sin[i];
    if(i<64u) v+=(int32_t)(((int64_t)(quarter_sin[i+1u]-v)*(int32_t)f)>>8);
    return (a&0x8000u)?-v:v;
}
static int32_t angle_cos(uint16_t a) { return angle_sin((uint16_t)(a+0x4000u)); }
void sm64ds_swim_leave(sm64ds_player_t *p) {
    p->swimming=0;p->swim_speed=0;p->pitch=0;p->yaw_speed=0;
    p->velocity_y=0;p->air_ticks=0;p->heal_ticks=0;
}
void sm64ds_swim_enter(sm64ds_player_t *p,int32_t surface) {
    /* St_Swim_Init: the fall carries on as a dive that the water slows. */
    p->swimming=1;p->water_y=surface;
    p->swim_speed=p->velocity_y<-SWIM_ENTRY_MAX?-SWIM_ENTRY_MAX:
                  (p->velocity_y>0?0:p->velocity_y);
    p->swim_phase=0;p->swim_timer=0;p->swim_released=0;
    p->pitch=0;p->yaw_speed=0;p->velocity_y=0;p->grounded=0;
    p->air_ticks=0;p->heal_ticks=0;
}
/* func_ov002_020ce324: at the surface, a jump with the pad held back or a
 * wall ahead leaves the water. */
static int swim_jump_out(sm64ds_player_t *p,uint8_t jump,int32_t float_y) {
    if(!jump||p->feet.y+SWIM_DEEP<=float_y)return 0;
    if(p->swim_pitch<=0&&!p->swim_wall)return 0;
    sm64ds_swim_leave(p);
    p->velocity_y=3*ONE;p->grounded=0;++p->jumps;
    return 1;
}
void sm64ds_swim_step(sm64ds_player_t *p,const sm64ds_collision_t *w,uint8_t jump) {
    int32_t surface=0;
    if(!sm64ds_water_surface(w,p->feet.x,p->feet.z,p->feet.y-SWIM_EXIT,&surface)) {
        sm64ds_swim_leave(p);   /* out of the water's reach: fall or walk */
        return;
    }
    p->water_y=surface;
    const int32_t float_y=surface-SWIM_FLOAT;
    /* func_ov002_020cec2c: deep water drains health, the surface restores it. */
    if(p->feet.y+SWIM_DEEP<=float_y) {
        p->heal_ticks=0;
        if(++p->air_ticks>=SWIM_AIR_STEPS) {
            p->air_ticks=0;
            if(p->health<=1) {p->health=0;p->dead=1;p->death_timer=90;return;}
            --p->health;
        }
    } else {
        p->air_ticks=0;
        if(++p->heal_ticks>=SWIM_HEAL_STEPS) {p->heal_ticks=0;sm64ds_player_heal(p,1);}
    }
    if(p->swim_timer)--p->swim_timer;
    /* func_ov002_020cd71c: the d-pad turns, faster while not stroking. */
    {
        const int still=p->swim_speed==0;
        const int32_t target=-p->swim_turn*(still?0x190:0x120);
        const int32_t accel=still?0x10:0x8;
        int32_t s=p->yaw_speed;
        if(target>0&&s<0) {s+=0x10;if(s>0x40)s=0x40;}
        else if(target<0&&s>0) {s-=0x10;if(s<-0x40)s=-0x40;}
        else s=approach(s,target,target?accel:0x10);
        p->yaw_speed=(int16_t)s;
        p->yaw=(uint16_t)(p->yaw+s);
    }
    /* func_ov002_020cd550: the pad pitches the nose; back rises. */
    if(p->swim_phase>0) {
        int32_t pitch=approach(p->pitch,-p->swim_pitch*0x3f00,p->pitch>0?0x80:0x100);
        if(p->grounded&&pitch>0) pitch=approach(pitch,0,0x100);
        p->pitch=(int16_t)pitch;
    }
    const uint8_t held=p->swim_stroke_held;
    switch(p->swim_phase) {
    case 0:   /* the dive slows down */
        p->swim_speed=approach(p->swim_speed,0,0x1e00);
        if(!p->swim_speed) {p->swim_phase=1;p->swim_timer=60;}
        break;
    case 1:   /* floating */
        p->swim_speed=approach(p->swim_speed,0,p->swim_timer?0xc0:0x300);
        if(swim_jump_out(p,jump,float_y))return;
        if(held) {p->swim_phase=2;p->swim_timer=30;p->swim_released=0;}
        break;
    case 2: { /* a stroke */
        const int32_t accel=p->swim_timer>=20?0x300:p->swim_timer<=8?0x900:0;
        p->swim_speed=approach(p->swim_speed,SWIM_STROKE,accel);
        if(p->swim_timer<20&&!held)p->swim_released=1;
        if(!p->swim_timer) {
            if(p->swim_released) {p->swim_phase=4;p->swim_timer=14;}
            else p->swim_phase=3;
        }
        break; }
    case 3:   /* the stroke held */
        p->swim_speed=approach(p->swim_speed,SWIM_HOLD,0xc0);
        if(swim_jump_out(p,jump,float_y))return;
        if(!held) {p->swim_phase=4;p->swim_timer=14;}
        break;
    default:  /* gliding out of a stroke */
        p->swim_speed=approach(p->swim_speed,0,0x180);
        if(swim_jump_out(p,jump,float_y))return;
        if(!p->swim_timer) {
            if(held) {p->swim_phase=2;p->swim_timer=30;p->swim_released=0;}
            else p->swim_phase=1;
        }
        break;
    }
    /* func_ov002_020cd218 and 020ceaf4: the speed along the pitch, plus a
     * drift up near the surface and down in deep water. */
    int32_t horizontal,vertical;
    if(!p->swim_phase) {horizontal=0;vertical=p->swim_speed;}
    else {
        horizontal=mul(p->swim_speed,angle_cos((uint16_t)p->pitch));
        vertical=-mul(p->swim_speed,angle_sin((uint16_t)p->pitch));
    }
    vertical+=float_y-p->feet.y<SWIM_DRIFT_DEPTH?SWIM_RISE:-SWIM_SINK;
    int32_t dx=mul(horizontal,angle_sin(p->yaw)),dz=mul(horizontal,angle_cos(p->yaw));
    if(p->knock_x||p->knock_z) {
        dx+=p->knock_x/2;dz+=p->knock_z/2;
        p->knock_x-=p->knock_x/8;p->knock_z-=p->knock_z/8;
    }
    p->velocity_y=vertical;
    p->moving=p->swim_speed!=0;p->running=0;
    uint32_t walls=0;
    for(int step=0;step<4;++step) {
        p->feet.x+=dx/4;p->feet.z+=dz/4;p->feet.y+=vertical/4;
        walls+=sm64ds_collision_push_player(p,w,0);
        int32_t floor=0;
        /* Touching ground within a sixteenth; the drift may still lift off it. */
        if(sm64ds_floor_query(w,p->feet.x,p->feet.z,p->feet.y+STEP,&floor,0,0,0,1)&&
           p->feet.y<=floor+ONE/16) {
            if(p->feet.y<floor) p->feet.y=floor;
            p->grounded=1;
            if(p->velocity_y<0)p->velocity_y=0;
        } else p->grounded=0;
    }
    p->swim_wall=walls!=0;
    /* func_ov002_020ce5f8: the float caps a rise; ground above it walks out. */
    if(p->feet.y>=float_y) {
        if(!p->grounded) {
            if(vertical>=0) {p->feet.y=float_y;p->velocity_y=0;}
        } else if(p->feet.y>float_y+SWIM_GROUND_EXIT) {
            int32_t floor=0;
            sm64ds_swim_leave(p);
            if(sm64ds_floor_query(w,p->feet.x,p->feet.z,p->feet.y+STEP,&floor,0,0,0,1)) p->feet.y=floor;
        }
    }
}
