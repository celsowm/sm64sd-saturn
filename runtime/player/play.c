#include "player.h"
#include "../world/collision_internal.h"
#include <saturn/math2d.h>
#include <limits.h>

#define ONE 65536
#define RADIUS (3*ONE)
#define HEIGHT (12*ONE)
#define STEP (2*ONE)
static int32_t mul(int32_t a,int32_t b) { return (int32_t)(((int64_t)a*b)/ONE); }
/* CLPS traction=3 slopes (>~20 deg, ny < 0.94) and steep cliffs (>~49.5 deg,
 * ny < 0.65) cannot be climbed; 45 deg stairs (ny ~ 0.68-0.71, traction != 3)
 * remain freely walkable. */
#define SLIPPERY_NORMAL_Y 61600
#define STEEP_NORMAL_Y 42598
/* Terrace climbing. CLIMB_MAX is the tallest lip and CLIMB_SPEED is the rise
 * per simulation step. */
#define CLIMB_MAX (88*ONE)
#define CLIMB_SPEED (4*ONE)
#define CLIMB_REACH (1*ONE)          /* wall probe distance past the body */
#define CLIMB_COOLDOWN 30
#define CLIMB_TIMEOUT 90
#define SWIM_FLOAT (ONE*512/100)
void sm64ds_player_reset(sm64ds_player_t *p) {
    p->feet=p->spawn;p->velocity_y=0;p->knock_x=p->knock_z=0;p->grounded=0;p->moving=0;p->running=0;
    sm64ds_swim_leave(p);
    p->climbing=0;p->climb_cooldown=0;p->climb_top=(sat_vec3_t){0,0,0};p->climb_steps=0;
    if(!p->max_health)p->max_health=SM64DS_PLAYER_MAX_HEALTH;
    p->health=p->max_health;p->invuln=0;p->dead=0;p->death_timer=0;
    p->grabbed=0;p->talking=0;p->talk_advance=0;p->cannon_turn=0;p->cannon_pitch=0;p->cannon_fire=0;
    p->thrown=0;p->thrown_vx=p->thrown_vy=p->thrown_vz=0;
    p->pounding=0;p->pound_landed=0;p->pound_input=0;
    p->punching=0;p->punch_dx=p->punch_dz=0;p->punch_input=0;
    p->held_yaw=0;
    ++p->resets;
}
void sm64ds_player_hurt(sm64ds_player_t *p,uint8_t damage,
                        int32_t push_x,int32_t push_z) {
    if(p->dead||p->invuln)return;
    if(!p->max_health)p->max_health=SM64DS_PLAYER_MAX_HEALTH;
    if(damage>=p->health)p->health=0;
    else p->health=(uint8_t)(p->health-damage);
    p->knock_x=push_x;p->knock_z=push_z;
    if(p->climbing) {p->climbing=0;p->climb_cooldown=CLIMB_COOLDOWN;}
    p->pounding=0;   /* a hit cancels the pound dive */
    p->punching=0;
    if(p->swimming) p->swim_speed=0;   /* a hit stops the stroke, not the swim */
    else {p->velocity_y=3*ONE;p->grounded=0;}
    if(!p->health) {
        p->dead=1;p->death_timer=90;p->invuln=0;
    } else p->invuln=45;
}
void sm64ds_player_heal(sm64ds_player_t *p,uint8_t amount) {
    if(p->dead)return;
    uint16_t total=(uint16_t)p->health+amount;
    p->health=(uint8_t)(total>p->max_health?p->max_health:total);
}
void sm64ds_player_add_coins(sm64ds_player_t *p,uint16_t amount) {
    uint16_t before=p->coins;
    p->coins=(uint16_t)(before+amount);
    if(p->coins/50u>before/50u)sm64ds_player_heal(p,1);
}
void sm64ds_player_step(sm64ds_player_t *p,const sm64ds_collision_t *w,
                        int32_t dx,int32_t dz,uint8_t jump,uint8_t run) {
    if(p->invuln)--p->invuln;
    if(p->dead) {
        if(--p->death_timer==0)sm64ds_player_reset(p);
        return;
    }
    ++p->ticks;
    p->pound_landed=0;
    const uint8_t pound_req=p->pound_input;
    p->pound_input=0;
    const uint8_t punch_req=p->punch_input;
    p->punch_input=0;
    if(p->punching) --p->punching;
    if(p->grabbed) return;   /* King Bob-omb carry: the sim sets feet */
    if(p->talking) return;   /* buddy/boss talk: input locked by the sim */
    if(p->thrown) {
        /* Launched by the king: ballistic at the launch velocity with the
         * normal gravity, no input, until a floor is met. */
        p->thrown_vy-=ONE/8;
        if(p->thrown_vy< -6*ONE)p->thrown_vy=-6*ONE;
        const int32_t old_y=p->feet.y;
        for(int step=0;step<4&&p->thrown;++step) {
            p->feet.x+=p->thrown_vx/4;p->feet.z+=p->thrown_vz/4;
            p->feet.y+=p->thrown_vy/4;
            sm64ds_collision_push_player(p,w,0);
            int32_t floor=0;sat_vec3_t fnorm={0,ONE,0};uint8_t fslip=0;
            if(p->thrown_vy<=0&&sm64ds_floor_query(w,p->feet.x,p->feet.z,
                    old_y+ONE/4,&floor,&fnorm,&fslip,0,1)&&
               p->feet.y<=floor+ONE/8) {
                p->feet.y=floor;p->thrown=0;
                p->thrown_vx=p->thrown_vy=p->thrown_vz=0;
                p->velocity_y=0;p->knock_x=p->knock_z=0;p->grounded=1;
                ++p->landings;
                sm64ds_swim_leave(p);
            } else p->grounded=0;
        }
        if(p->thrown) {
            int32_t surface=0;
            if(sm64ds_water_surface(w,p->feet.x,p->feet.z,p->feet.y,&surface)&&
               p->feet.y<surface-SWIM_FLOAT) {
                p->thrown=0;p->thrown_vx=p->thrown_vy=p->thrown_vz=0;
                sm64ds_swim_enter(p,surface);
            }
        }
        if(p->thrown&&p->feet.y< -160*ONE)sm64ds_player_reset(p);
        return;
    }
    if (jump) p->held_yaw=0;   /* unused; kept for ABI stability */
    if(p->swimming) {
        p->pounding=0;
        sm64ds_swim_step(p,w,jump);
        if(p->feet.y< -160*ONE)sm64ds_player_reset(p);
        return;
    }
    const sat_vec3_t movement={dx,0,dz};
    if(p->knock_x||p->knock_z) {
        dx+=p->knock_x;dz+=p->knock_z;
        p->knock_x-=p->knock_x/8;p->knock_z-=p->knock_z/8;
    }
    /* Ground pound: shoulder press in the air dives at terminal speed
     * with no horizontal control until touchdown (latch for actors). */
    if(pound_req&&!p->grounded&&!p->climbing) p->pounding=1;
    /* Punch: B tap while grounded starts an 8-step swing (the first
     * five steps are the active hit window, seen by actors). */
    if(punch_req&&p->grounded&&!p->climbing&&!p->swimming&&!p->punching) {
        p->punching=8;
        p->punch_dx=sat_sin_deg((int32_t)p->yaw*360);
        p->punch_dz=sat_cos_deg((int32_t)p->yaw*360);
    }
    if(p->pounding) {
        dx=0;dz=0;
        if(p->velocity_y>-6*ONE) p->velocity_y=-6*ONE;
    }
    p->moving=dx!=0||dz!=0;p->running=p->moving&&run;
    if(p->climb_cooldown)--p->climb_cooldown;
    if(p->climbing) { sm64ds_climb_step(p,w,jump); return; }
    if(p->grounded) {
        int32_t cur_floor=0;sat_vec3_t cur_normal={0,ONE,0};uint8_t cur_slip=0;
        if(sm64ds_floor_query(w,p->feet.x,p->feet.z,p->feet.y+STEP,&cur_floor,&cur_normal,&cur_slip,0,1) &&
           cur_slip && p->feet.y<=cur_floor+STEP) {
            jump=0;
            int64_t hsq=((int64_t)cur_normal.x*cur_normal.x+
                         (int64_t)cur_normal.z*cur_normal.z)/ONE;
            if(hsq>ONE/256) {
                int64_t along=((int64_t)dx*cur_normal.x+(int64_t)dz*cur_normal.z)/ONE;
                if(along<0) {
                    dx-=(int32_t)(along*cur_normal.x/hsq);
                    dz-=(int32_t)(along*cur_normal.z/hsq);
                }
            }
            /* Smooth downhill slide along the slope's horizontal normal. */
            const int32_t slide=(ONE*5)/2;
            dx+=mul(slide,cur_normal.x);
            dz+=mul(slide,cur_normal.z);
        }
    }
    if(jump&&p->grounded) {p->velocity_y=3*ONE;p->grounded=0;++p->jumps;}
    int32_t old_y=p->feet.y;
    p->velocity_y-=ONE/8;
    if(p->velocity_y< -6*ONE)p->velocity_y=-6*ONE;
    const uint32_t wall_hits_before=p->wall_hits;
    /* Substeps keep every movement shorter than the collision radius. */
    for(int step=0;step<4;++step) {
        p->feet.x+=dx/4;p->feet.z+=dz/4;p->feet.y+=p->velocity_y/4;
        sm64ds_collision_push_player(p,w,0);
        int32_t floor=0;sat_vec3_t fnorm={0,ONE,0};uint8_t fslip=0;
        int32_t limit=old_y+(p->grounded?STEP:ONE/4);
        if(p->velocity_y<=0&&sm64ds_floor_query(w,p->feet.x,p->feet.z,limit,&floor,&fnorm,&fslip,0,1)&&
           p->feet.y<=floor+(p->grounded?STEP:ONE/8)) {
            if(!p->grounded) {
                ++p->landings;
                if(fslip) {
                    p->feet.x+=mul(ONE/2,fnorm.x);
                    p->feet.z+=mul(ONE/2,fnorm.z);
                }
            }
            p->feet.y=floor;p->velocity_y=0;p->grounded=1;
            if(p->pounding) { p->pounding=0; p->pound_landed=1; }
        } else p->grounded=0;
    }
    /* Deeper than the float under a water surface: swim. Shallower water is
     * waded through on its floor. */
    {
        int32_t surface=0;
        if(sm64ds_water_surface(w,p->feet.x,p->feet.z,p->feet.y,&surface)&&
           p->feet.y<surface-SWIM_FLOAT) sm64ds_swim_enter(p,surface);
        else if(w->climb_enabled && p->grounded && !p->climb_cooldown &&
                p->wall_hits!=wall_hits_before && (movement.x||movement.z)) {
            sm64ds_climb_start(p,w,movement);
        }
    }
    if(p->feet.y< -160*ONE)sm64ds_player_reset(p);
}
/* Clamp a world coordinate to a grid column/row index in [0, n). */
uint8_t sm64ds_camera_select(const int32_t *clearance,uint8_t count,
                             uint8_t previous,int32_t minimum,int32_t restore) {
    if (!clearance || !count) return 0;
    if (clearance[0]>=restore) return 0;
    if (previous>0 && previous<count && clearance[previous]>=minimum) return previous;
    uint8_t best=0;
    for (uint8_t i=1;i<count;++i) {
        if (clearance[i]>=minimum) return i;
        if (clearance[i]>clearance[best]) best=i;
    }
    return best;
}
