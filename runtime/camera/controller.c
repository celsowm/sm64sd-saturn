#include "controller.h"
#include <saturn/app.h>
#include <saturn/math2d.h>
#include <saturn/transform3d.h>
#define ONE 65536
#define CAM_DS_DISTANCE 45
#define CAM_DS_FOCUS_UP (10*ONE+ONE/3)
#define CAM_DS_LOOK_AHEAD (4*ONE+ONE/2)
#define CAM_DS_HIGH_DISTANCE 48
#define CAM_DS_HIGH_PITCH_RATIO 32375
#define CAM_DS_PITCH_RATIO 16751
#define CAM_DS_DMIN 2410107
#define CAM_DS_DMAX 3291854
const int16_t camera_offsets[8]={0,45,-45,90,-90,135,-135,180};
static const int32_t camera_safe_min=12*ONE;
static uint64_t cam_isqrt64(uint64_t rem) {
    uint64_t n=0,bit=(uint64_t)1<<62;
    while (bit>rem) bit>>=2;
    while (bit) { if (rem>=n+bit) { rem-=n+bit; n=(n>>1)+bit; } else n>>=1; bit>>=2; }
    return n;
}
static void camera_look_ahead(camera_controller_t *c) {
    const int32_t dx=c->view.target.x-c->view.eye.x,dz=c->view.target.z-c->view.eye.z;
    const int64_t n2=(int64_t)dx*dx+(int64_t)dz*dz;
    if (n2<=0) return;
    const uint64_t n=cam_isqrt64((uint64_t)n2);
    if (!n) return;
    c->view.target.x+=(int32_t)(((int64_t)dx*CAM_DS_LOOK_AHEAD)/(int64_t)n);
    c->view.target.z+=(int32_t)(((int64_t)dz*CAM_DS_LOOK_AHEAD)/(int64_t)n);
}
/* DS follow solver (decompiled 0x02009E60, constants scaled to Saturn units):
 * the eye keeps its 3D distance from the look-at inside [36.8, 50.2]; outside
 * it the distance eases 25% per 60 Hz step toward the nearer limit (too far:
 * the whole eye-look vector shrinks; too near: the horizontal part grows and
 * the height is kept). The eye height eases 18.75% per step (max 1.28) toward
 * the ground under Mario plus 21.7 (33.9 with the X pose). A blocked ray from
 * the look-at pulls the eye in; it is not written back, so the c->view
 * recovers when the way clears. */
/* Distance windows of the DS camera parameter blocks (fields [7]/[8] times the
 * 0x2910/4096 zoom, 0.064 units per DS unit), 16.16. */
static void camera_window(const sm64ds_collision_t *world,int32_t *mn,int32_t *mx) {
    static const int32_t win[][2]={{2410107,3291854},{3443479,3808540},{3960162,4477529},
        {2754564,3636311},{1205600,1377829},{3789029,4133487}};
    unsigned pick=0;
    const uint16_t attr=sm64ds_last_floor_attribute();
    if (world->cam_clps && attr<world->cam_clps_count) {
        const unsigned w=world->cam_clps[attr],beh=w>>8,view=w&0xFFu;
        unsigned type=0xFFu;
        if (beh && view!=0x3Fu && view<world->cam_view_count)
            type=world->cam_view_types[view];
        if (type==0u) pick=1;                       /* type 0 block */
        else if (type==1u) pick=2;                  /* type 1 block */
        else if (type==4u||type==5u||type==6u) pick=0;
        else if (beh==10u) pick=3;
        else if (beh==11u) pick=4;
        else if (beh==9u||beh==2u) pick=5;
    }
    *mn=win[pick][0];*mx=win[pick][1];
}
  /* persistent DS eye (before the wall pull-in) */
static void camera_ds_follow(camera_controller_t *c,const sm64ds_player_t *p,const sm64ds_collision_t *world) {
    if (!c->smooth_valid) { c->previous_eye=c->view.eye; c->smooth_valid=1; }
    /* Look-ahead first: the DS measures the eye distance to the look point. */
    c->view.eye=c->previous_eye;
    camera_look_ahead(c);
    const sat_vec3_t look=c->view.target;
    uint32_t n=c->steps>6u?6u:c->steps;
    int32_t ground=p->feet.y;
    {   int32_t fy;
        if (sm64ds_floor(world,p->feet.x,p->feet.z,p->feet.y+8*ONE,&fy)) ground=fy;
    }
    int32_t dmin=CAM_DS_DMIN,dmax=CAM_DS_DMAX;
    camera_window(world,&dmin,&dmax);
    const int32_t up=c->high?33*ONE+ONE*9/10:21*ONE+ONE*7/10;
    const int32_t want_y=ground+up;
    const int32_t s=sat_sin_deg(c->yaw_view*ONE),co=sat_cos_deg(c->yaw_view*ONE);
    for (uint32_t i=0;i<n;++i) {
        c->tick_eye^=1u;
        if (c->tick_eye) continue;
        int32_t dx=c->previous_eye.x-look.x,dz=c->previous_eye.z-look.z,dy=c->previous_eye.y-look.y;
        int64_t h=(int64_t)cam_isqrt64((uint64_t)((int64_t)dx*dx+(int64_t)dz*dz));
        const int64_t d2=h*h+(int64_t)dy*dy;
        const int64_t D=(int64_t)cam_isqrt64((uint64_t)d2);
        if (D>dmax) {
            const int64_t Dn=D+(dmax-D)/4;
            const int32_t r=sat_fx16_div((int32_t)Dn,(int32_t)D);
            h=sat_fx16_mul((int32_t)h,r);dy=sat_fx16_mul(dy,r);
        } else if (D<dmin) {
            const int64_t Dn=D+(dmin-D)/4;
            const int64_t h2=Dn*Dn-(int64_t)dy*dy;
            h=h2>(int64_t)ONE*ONE?(int64_t)cam_isqrt64((uint64_t)h2):ONE;
        }
        {   const int64_t hc=(int64_t)cam_isqrt64((uint64_t)((int64_t)dx*dx+(int64_t)dz*dz));
            if (c->moving && !c->swing_on && !c->recentre && hc>0) {
                /* keep the eye's own direction, only its distance changes */
                const int32_t r=sat_fx16_div((int32_t)h,(int32_t)hc);
                c->previous_eye.x=look.x+sat_fx16_mul(dx,r);
                c->previous_eye.z=look.z+sat_fx16_mul(dz,r);
            } else {
                c->previous_eye.x=look.x+sat_fx16_mul(s,(int32_t)h);
                c->previous_eye.z=look.z+sat_fx16_mul(co,(int32_t)h);
            }
        }
        c->previous_eye.y=look.y+dy;
        int32_t step=sat_fx16_mul(want_y-c->previous_eye.y,12288);     /* 0x300/4096 */
        if (step>82*ONE/64) step=82*ONE/64;                    /* 20 DS units */
        if (step<-82*ONE/64) step=-82*ONE/64;
        c->previous_eye.y+=step;
    }
    const int32_t t=sm64ds_camera_fraction(world,&look,&c->previous_eye);
    if (t<ONE) {
        /* DS 0x02009E60: a blocked ray against a wall (|ny| < 0xb51/4096)
         * sets a swing goal along the wall, on the side nearer the current
         * c->heading_yaw (wall direction + 0x8000, then +-0x4000). */
        sat_vec3_t n;
        sm64ds_camera_hit_normal(&n);
        if ((n.y<0?-n.y:n.y)<46341) {
            const int32_t wall=(int32_t)(uint16_t)sat_atan2_16(n.x,n.z)+0x8000;
            const int32_t cur16=((int32_t)c->heading_yaw*65536/360);
            int32_t goal=wall+(((int16_t)(wall-cur16)<0)?0x4000:-0x4000);
            goal&=0xFFFF;
            if (c->swing_on) {
                const int32_t d=(int16_t)(goal-c->swing_goal);
                if (d>0x3FFF||d<-0x3FFF) goal=c->swing_goal;
            }
            c->swing_goal=goal;c->swing_on=1;
        }
    }
    c->view.target=look;
    c->view.eye=(sat_vec3_t){look.x+sat_fx16_mul(c->previous_eye.x-look.x,t),
        look.y+sat_fx16_mul(c->previous_eye.y-look.y,t),
        look.z+sat_fx16_mul(c->previous_eye.z-look.z,t)};
    /* The DS stores the pulled-in eye (+0x8C): the distance window then pushes
     * it back out next step while the ray pulls it in again. */
    c->previous_eye=c->view.eye;
}
static sat_vec3_t camera_candidate(camera_controller_t *c,int angle,int32_t distance) {
    int32_t s=sat_sin_deg(angle*ONE),co=sat_cos_deg(angle*ONE);
    return (sat_vec3_t){c->view.target.x+sat_fx16_mul(s,distance),
        c->view.target.y+sat_fx16_mul(distance,c->high?CAM_DS_HIGH_PITCH_RATIO:CAM_DS_PITCH_RATIO),c->view.target.z+sat_fx16_mul(co,distance)};
}
static void update_camera_alive(camera_controller_t *,const sm64ds_player_t *,const sm64ds_collision_t *,camera_telemetry_t *);
void camera_controller_update(camera_controller_t *c,const sm64ds_player_t *p,const sm64ds_collision_t *world,camera_telemetry_t *telemetry) {
    if (!p->dead) {
        update_camera_alive(c,p,world,telemetry);
        return;
    }
    /* Death cam: hold the last good view. */
    telemetry->requested_yaw=c->heading_yaw;
    telemetry->actual_yaw=c->yaw_view;
    telemetry->clearance=c->previous_clearance;
    SAT_PANIC_IF_ERROR(sat_camera3d_update(&c->view));
}

static void update_camera_alive(camera_controller_t *c,const sm64ds_player_t *p,const sm64ds_collision_t *world,camera_telemetry_t *telemetry) {
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_ABSOLUTE_CAMERA
    c->view.eye=(sat_vec3_t){SM64DS_DIAG_CAMERA_X*ONE,SM64DS_DIAG_CAMERA_Y*ONE,SM64DS_DIAG_CAMERA_Z*ONE};
    c->view.target=(sat_vec3_t){SM64DS_DIAG_TARGET_X*ONE,SM64DS_DIAG_TARGET_Y*ONE,SM64DS_DIAG_TARGET_Z*ONE};
    c->yaw_view=((SM64DS_DIAG_YAW%360)+360)%360;
    telemetry->requested_yaw=c->yaw_view;
    telemetry->actual_yaw=c->yaw_view;
    telemetry->clearance=-ONE;
    SAT_PANIC_IF_ERROR(sat_camera3d_update(&c->view));
    return;
#endif
    c->view.target=(sat_vec3_t){p->feet.x,p->feet.y+CAM_DS_FOCUS_UP,p->feet.z};
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FIXED_CAMERA
    int32_t distance=SM64DS_DIAG_CAMERA_DISTANCE*ONE;
#else
    int32_t distance=(c->high?CAM_DS_HIGH_DISTANCE:CAM_DS_DISTANCE)*ONE;
#endif
    /* A swimmer sees the water volume from a wider berth: a wall a few units
     * behind the camera would fill the view, so ask for more room first. */
    const int32_t keep=p->swimming?40*ONE:20*ONE,restore=p->swimming?50*ONE:25*ONE;
    sat_vec3_t candidates[8];int32_t fractions[8]={0},clearance[8]={0};
    candidates[0]=camera_candidate(c,c->heading_yaw,distance);
    fractions[0]=sm64ds_camera_fraction(world,&c->view.target,&candidates[0]);
    clearance[0]=sat_fx16_mul(distance,fractions[0]);
    /* DS: no side candidates; a blocked ray pulls the eye in and swings the
     * c->heading_yaw along the wall (camera_ds_follow). */
    c->choice=0;(void)restore;
    if (0) {
        if (c->choice>0 && c->choice<8) {
            int angle=(c->heading_yaw+camera_offsets[c->choice]+360)%360;
            candidates[c->choice]=camera_candidate(c,angle,distance);
            fractions[c->choice]=sm64ds_camera_fraction(world,&c->view.target,&candidates[c->choice]);
            clearance[c->choice]=sat_fx16_mul(distance,fractions[c->choice]);
        }
        if (!c->choice || clearance[c->choice]<keep) {
            for (uint8_t i=1;i<8;++i) {
                if (i==c->choice) continue;
                int angle=(c->heading_yaw+camera_offsets[i]+360)%360;
                candidates[i]=camera_candidate(c,angle,distance);
                fractions[i]=sm64ds_camera_fraction(world,&c->view.target,&candidates[i]);
                clearance[i]=sat_fx16_mul(distance,fractions[i]);
            }
            c->choice=sm64ds_camera_select(clearance,8,c->choice,keep,restore);
        }
    }
    c->yaw_view=(c->heading_yaw+camera_offsets[c->choice]+360)%360;
    const sat_vec3_t desired=candidates[c->choice];
    const int32_t t=fractions[c->choice];
    /* If no candidate clears the safe minimum, hold the previous c->view
     * position rather than backing into Mario. */
    if (clearance[c->choice]>=camera_safe_min) {
        c->view.eye=(sat_vec3_t){c->view.target.x+sat_fx16_mul(desired.x-c->view.target.x,t),
            c->view.target.y+sat_fx16_mul(desired.y-c->view.target.y,t),
            c->view.target.z+sat_fx16_mul(desired.z-c->view.target.z,t)};
        if (!c->smooth_valid) c->previous_eye=c->view.eye;
        c->previous_clearance=clearance[c->choice];
        c->last_good_yaw=c->heading_yaw;
    } else if (0) {
        /* Only hold the last good view when the *forward* candidate is
         * blocked. A side/back choice that is merely tight should still be
         * used (this is what lets the camera swing around the castle wall). */
        c->view.eye=c->previous_eye;
        telemetry->clearance=c->previous_clearance;
        c->heading_yaw=c->last_good_yaw>=0?c->last_good_yaw:c->heading_yaw;
        c->yaw_view=(c->heading_yaw+camera_offsets[c->choice]+360)%360;
        camera_look_ahead(c);
        SAT_PANIC_IF_ERROR(sat_camera3d_update(&c->view));
        return;
    } else {
        c->view.eye=(sat_vec3_t){c->view.target.x+sat_fx16_mul(desired.x-c->view.target.x,t),
            c->view.target.y+sat_fx16_mul(desired.y-c->view.target.y,t),
            c->view.target.z+sat_fx16_mul(desired.z-c->view.target.z,t)};
        if (!c->smooth_valid) c->previous_eye=c->view.eye;
        c->previous_clearance=clearance[c->choice];
        c->last_good_yaw=c->heading_yaw;
    }
    telemetry->requested_yaw=c->heading_yaw;
    telemetry->actual_yaw=c->yaw_view;
    telemetry->clearance=clearance[c->choice];
#if !(SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FIXED_CAMERA)
    camera_ds_follow(c,p,world);
#else
    camera_look_ahead(c);
#endif
    SAT_PANIC_IF_ERROR(sat_camera3d_update(&c->view));
}
static int32_t cam_ease16(int32_t cur,int32_t goal,int32_t div,int32_t mx,int32_t mn) {
    const int32_t diff=(int16_t)(goal-cur);
    if (!diff) return cur;
    int32_t st=diff/div;
    if (st>mn||st<-mn) { if (st>mx) st=mx; if (st<-mx) st=-mx; return cur+st; }
    if (diff<0) { cur-=mn; if ((int16_t)(goal-cur)>=0) cur=goal; }
    else { cur+=mn; if ((int16_t)(goal-cur)<1) cur=goal; }
    return cur;
}
void camera_controller_follow(camera_controller_t *c,const sm64ds_player_t *p,int facing,int moving) {
    c->tick_yaw^=1u;
    if (c->tick_yaw) return;
    (void)moving;
    c->moving=(p->feet.x!=c->prev_x||p->feet.z!=c->prev_z)?1:0;
    c->prev_x=p->feet.x;c->prev_z=p->feet.z;
    int fast=0;
    int32_t eye_yaw=-1;
    if (c->smooth_valid && !c->swing_on && !c->recentre) {
        /* DS 0x02009E60: the yaw is the angle of eye - look. With the eye
         * farther (horizontally) than block field [1] x zoom (28.7 units) and
         * Mario moving it is left alone; at or inside that radius it eases
         * toward his facing with max 0x600 whether he moves or not. */
        const int32_t ex=c->previous_eye.x-c->view.target.x,ez=c->previous_eye.z-c->view.target.z;
        if (ex||ez) {
            eye_yaw=(int32_t)(uint16_t)sat_atan2_16(ex,ez);
            fast=((int64_t)ex*ex+(int64_t)ez*ez)<=(int64_t)1881011*1881011;
            if (c->moving && !fast) {
                c->heading_yaw=(int)((eye_yaw*360)>>16)%360;
                c->yaw_acc=eye_yaw-((int32_t)c->heading_yaw*65536/360);
                return;
            }
        }
    }
    const int behind=(facing+180-camera_offsets[c->choice]+720)%360;
    int32_t cur=fast?eye_yaw:((int32_t)c->heading_yaw*65536/360)+c->yaw_acc;
    const int32_t goal=((int32_t)behind*65536/360);
    if (c->swing_on) {
        /* Wall swing: divisor 0x10, max 0x200, min 0x100 (DS +0x186 ease). */
        if (!(int16_t)(c->swing_goal-cur)) c->swing_on=0;
        else cur=cam_ease16(cur,c->swing_goal,0x10,0x200,0x100);
    } else if (c->recentre) {
        /* L: ease 1/4 of the way, 0x800 max, 0x400 min (observed DS steps
         * 2048 x3, 1727, 1297, 1045, 1042, 1027, 755, then snap). */
        if (!(int16_t)(goal-cur)) { c->recentre=0; return; }
        cur=cam_ease16(cur,goal,4,0x800,0x400);
    } else {
        /* Drift: divisor 0x14, max 0x64, min 0x28. */
        cur=cam_ease16(cur,goal,0x14,fast?0x600:0x64,0x28);
    }
    cur&=0xFFFF;
    c->heading_yaw=(int)((cur*360)>>16)%360;
    c->yaw_acc=cur-((int32_t)c->heading_yaw*65536/360);
}
