#include "player.h"
#include "../world/collision_internal.h"
#define ONE 65536
#define RADIUS (3*ONE)
#define HEIGHT (12*ONE)
#define STEP (2*ONE)
#define CLIMB_MAX (88*ONE)
#define CLIMB_SPEED (4*ONE)
#define CLIMB_REACH ONE
#define CLIMB_COOLDOWN 30
#define CLIMB_TIMEOUT 90
static int32_t mul(int32_t a,int32_t b){return (int32_t)(((int64_t)a*b)/ONE);}
void sm64ds_climb_start(sm64ds_player_t *p,const sm64ds_collision_t *w,sat_vec3_t input) {
    const sm64ds_prism_t *wall=sm64ds_collision_climb_contact(w,&p->feet,input);
    if(!wall) return;
    const int32_t reach=RADIUS+CLIMB_REACH;
    const int32_t x=p->feet.x-mul(reach,wall->normal.x);
    const int32_t z=p->feet.z-mul(reach,wall->normal.z);
    int32_t top;
    uint8_t slippery;
    if(!sm64ds_floor_query(w,x,z,p->feet.y+CLIMB_MAX,&top,0,&slippery,0,1) ||
       slippery || top<=p->feet.y+STEP || top<wall->max.y-STEP) return;
    /* Land a body radius further onto the terrace so the wall push-out at the
     * end of the mantle cannot slide the player back over the lip. */
    {
        const int32_t deep=reach+RADIUS+ONE;
        const int32_t x2=p->feet.x-mul(deep,wall->normal.x);
        const int32_t z2=p->feet.z-mul(deep,wall->normal.z);
        int32_t top2;
        uint8_t slippery2;
        if(sm64ds_floor_query(w,x2,z2,p->feet.y+CLIMB_MAX,&top2,0,&slippery2,0,1) &&
           !slippery2 && top2>=top-STEP && top2<=top+STEP) {
            p->climb_top=(sat_vec3_t){x2,top2,z2};
            p->climbing=1;
            p->climb_steps=0;
            p->velocity_y=0;
            p->grounded=0;
            ++p->climb_count;
            return;
        }
    }
    p->climb_top=(sat_vec3_t){x,top,z};
    p->climbing=1;
    p->climb_steps=0;
    p->velocity_y=0;
    p->grounded=0;
    ++p->climb_count;
}

void sm64ds_climb_step(sm64ds_player_t *p,const sm64ds_collision_t *w,uint8_t jump) {
    if(jump || ++p->climb_steps>CLIMB_TIMEOUT) {
        p->climbing=0;
        p->climb_cooldown=CLIMB_COOLDOWN;
        if(jump) {
            p->velocity_y=3*ONE;
            ++p->jumps;
        }
        return;
    }
    p->feet.y+=CLIMB_SPEED;
    /* The underside of the terrace being climbed must not shove the body
     * back down: the top was validated when the mantle started. */
    sm64ds_collision_push_player(p,w,1);
    if(p->feet.y>=p->climb_top.y) {
        p->feet=p->climb_top;
        sm64ds_collision_push_player(p,w,0);
        p->grounded=1;
        p->climbing=0;
        p->climb_cooldown=CLIMB_COOLDOWN;
    }
}
