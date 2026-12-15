#include "simulation.h"

#include <saturn/math2d.h>
#include <saturn/input.h>
#include "doors.h"
#include "../actors/system.h"

#define ONE SAT_FX16_ONE

void stage_simulation_step(stage_simulation_t *s,
                           const sat_pad_state_t *pad, uint8_t jump) {
    sm64ds_player_t *player=s->player;
    camera_controller_t *camera=s->controller;
    const stage_desc_t *stage=s->stage;
    int *facing=s->facing;
    s->hit=(sm64ds_actor_hit_t){0};

    if (pad->held&SAT_PAD_L) camera->heading_yaw=(camera->heading_yaw+358)%360;
    if (pad->held&SAT_PAD_R) camera->heading_yaw=(camera->heading_yaw+2)%360;
    camera->yaw_view=(camera->heading_yaw+camera_offsets[camera->choice]+360)%360;

    int x=((pad->held&SAT_PAD_RIGHT)!=0)-((pad->held&SAT_PAD_LEFT)!=0);
    int z=((pad->held&SAT_PAD_DOWN)!=0)-((pad->held&SAT_PAD_UP)!=0);
    int32_t speed=(pad->held&SAT_PAD_B)?ONE*3/2:ONE*3/4;
#ifdef CASTLE_DS_WALK_SPEED
    /* Comparison builds use the measured DS walk acceleration curve. */
    {
        static uint16_t held_steps=0;
        held_steps=(x||z)?(held_steps<1000u?held_steps+1u:held_steps):0u;
        speed=held_steps<120u?ONE*288/1000:ONE*576/1000;
    }
#endif
    if (x&&z) speed=sat_fx16_mul(speed,46341);
    int32_t sin_yaw=sat_sin_deg(camera->yaw_view*ONE);
    int32_t cos_yaw=sat_cos_deg(camera->yaw_view*ONE);
    int32_t dx=sat_fx16_mul(x*cos_yaw+z*sin_yaw,speed);
    int32_t dz=sat_fx16_mul(z*cos_yaw-x*sin_yaw,speed);

    if (player->swimming) {
        /* St_Swim: the d-pad turns and pitches (back rises), A strokes. */
        player->swim_turn=(int8_t)x;
        player->swim_pitch=(int8_t)z;
        player->swim_stroke_held=(pad->held&SAT_PAD_A)!=0;
        dx=dz=0;
    } else if (x||z) {
        int heading=z<0?(x<0?225:x>0?135:180):z>0?(x<0?315:x>0?45:0):(x<0?270:90);
        *facing=(heading+camera->yaw_view)%360;
    }
    if (!player->swimming) player->yaw=(uint16_t)((uint32_t)*facing*65536u/360u);

    const uint32_t wall_hits_before=player->wall_hits;
    /* Ground pound input: airborne shoulder press (DS crouch button). */
    player->pound_input=(pad->pressed&SAT_PAD_L)!=0;
    /* Cannon aim inputs (consumed by the cannon behavior while riding). */
    player->punch_input=(pad->pressed&SAT_PAD_B)!=0;
    /* Dialogue advance: A edge while a talk lock is active. */
    player->talk_advance=(player->talking&&(pad->pressed&SAT_PAD_A)!=0)!=0;
    player->cannon_turn=(int8_t)x;
    player->cannon_pitch=(int8_t)(-z);
    player->cannon_fire=(pad->pressed&(SAT_PAD_A|SAT_PAD_B))!=0;
    const uint32_t jumps_before=player->jumps;
    sm64ds_player_step(player,s->collision,dx,dz,jump,(pad->held&SAT_PAD_B)!=0);
    stage_pass_doors_apply(stage->pass_door_positions,stage->pass_door_yaw_degrees,
        stage->pass_door_count,player,s->collision,wall_hits_before,facing);

    if (player->swimming) {
        *facing=(int)((((uint32_t)player->yaw*360u)+32768u)>>16)%360;
        /* The camera eases round behind the swimmer unless L/R steer it. */
        if (!(pad->held&(SAT_PAD_L|SAT_PAD_R))) {
            int behind=(*facing+180-camera_offsets[camera->choice]+720)%360;
            int turn=(behind-camera->heading_yaw+540)%360-180;
            camera->heading_yaw=(camera->heading_yaw+(turn>2?2:turn<-2?-2:turn)+360)%360;
        }
    } else if (!(pad->held&(SAT_PAD_L|SAT_PAD_R))) {
        camera_controller_follow(camera,player,*facing,x||z);
    }
    player->held_yaw=(uint16_t)((*facing+camera->yaw_view)%360);

    if (stage->actor_count) {
        sm64ds_actor_hit_t hit={0};
        /* Grab: an A edge that did not become a jump this step (mid-air
         * press). Grounded A presses jump instead, as before; requiring
         * !jump_pending made grabs depend on multi-step frames. */
        const uint8_t grab=(pad->pressed&SAT_PAD_A)&&player->jumps==jumps_before;
        const uint8_t throw=(pad->pressed&SAT_PAD_X)&&jump;
        sm64ds_actor_system_step(stage->actors,stage->actor_count,s->collision,
                                 player,grab,throw,&hit);
        s->hit=hit;
        *s->stars=(uint8_t)(*s->stars+hit.stars);
        if (hit.star_index) *s->star_bits|=hit.star_bit;
        if (hit.boss_defeated) *s->boss_defeated=1;
        if (hit.coins) sm64ds_player_add_coins(player,hit.coins);
        if (hit.player_launched) {
            /* King Bob-omb throw: ballistic flight from next step. */
            player->grabbed=0;player->thrown=1;
            player->thrown_vx=hit.launch_vx;player->thrown_vy=hit.launch_vy;
            player->thrown_vz=hit.launch_vz;
            player->knock_x=player->knock_z=0;
        }
        if (hit.player_carried) {
            player->grabbed=1;player->climbing=0;player->feet=hit.carry_pos;
        }
        player->talking = hit.player_talk != 0;
        player->talk_advance = 0;   /* consumed this step; sim re-feeds edges */
        if (hit.bounce) { player->velocity_y=4*ONE;player->grounded=0; }
        if (hit.count) {
            sm64ds_player_hurt(player,hit.damage?hit.damage:1,
                sat_fx16_mul(hit.push_x,2*ONE),sat_fx16_mul(hit.push_z,2*ONE));
        }
    }

    uint16_t next=!player->grounded?3:player->moving?(player->running?2:1):0;
    if (s->swim_animations && player->swimming)
        next=(player->swim_phase==2||player->swim_phase==3)?4:5;
    if (next!=*s->clip) { *s->clip=next;*s->anim_time=0; }
    *s->anim_time+=ONE/60;
}
