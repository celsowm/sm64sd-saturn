#include "../player/player.h"
#include "collision_internal.h"
#include <limits.h>
#define ONE 65536
static int32_t mul(int32_t a,int32_t b) { return (int32_t)(((int64_t)a*b)/ONE); }
static int32_t dot(sat_vec3_t a,sat_vec3_t b) { return (int32_t)(((int64_t)a.x*b.x+(int64_t)a.y*b.y+(int64_t)a.z*b.z)/ONE); }
static sat_vec3_t sub(sat_vec3_t a,sat_vec3_t b) { return (sat_vec3_t){a.x-b.x,a.y-b.y,a.z-b.z}; }
static int inside(const sm64ds_prism_t *p,sat_vec3_t point,int32_t margin) { sat_vec3_t r=sub(point,p->origin); return dot(r,p->edges[0])<=margin && dot(r,p->edges[1])<=margin && dot(r,p->edges[2])<=p->extent+margin && dot(r,p->edges[2])>=-margin; }
static int cell(const sm64ds_collision_t *w,int32_t x,int32_t z) { int32_t a=x-w->origin_x,b=z-w->origin_z; if(a<0||b<0)return -1; a/=32*ONE;b/=32*ONE; return a<w->nx&&b<w->nz ? b*w->nx+a : -1; }
#define SLIPPERY_NORMAL_Y 61600
#define STEEP_NORMAL_Y 42598
static int is_slippery_floor(const sm64ds_collision_t *w,const sm64ds_prism_t *p) { if(p->normal.y<STEEP_NORMAL_Y)return 1; return p->attribute<32u && (w->slippery_attrs&(1u<<p->attribute)) && p->normal.y<SLIPPERY_NORMAL_Y; }
static int is_water_floor(const sm64ds_collision_t *w,const sm64ds_prism_t *p) { return p->attribute<32u && (w->water_attrs&(1u<<p->attribute))!=0u; }
static int32_t plane_y(const sm64ds_prism_t *p,int32_t x,int32_t z) {
    return p->origin.y-(int32_t)(((int64_t)(x-p->origin.x)*p->normal.x+
                (int64_t)(z-p->origin.z)*p->normal.z)/p->normal.y);
}
/* The highest floor under `ceiling`. A solid query passes the water surface. */
static uint16_t g_last_floor_attr;
uint16_t sm64ds_last_floor_attribute(void) { return g_last_floor_attr; }
int sm64ds_floor_query(const sm64ds_collision_t *w,int32_t x,int32_t z,
                       int32_t ceiling,int32_t *height,sat_vec3_t *normal,
                       uint8_t *slippery,uint8_t *water,uint8_t solid) {
    int bin=cell(w,x,z),found=0;
    int32_t best=INT32_MIN;
    uint8_t best_slippery=0,best_water=0;
    uint16_t best_attr=0;
    if(bin<0)return 0;
    for(uint32_t k=w->offsets[bin];k<w->offsets[bin+1];++k) {
        const sm64ds_prism_t *p=&w->prisms[w->indices[k]];
        if(p->normal.y<ONE/2||x<p->min.x||x>p->max.x||z<p->min.z||z>p->max.z)continue;
        if(solid&&is_water_floor(w,p))continue;
        int32_t y=plane_y(p,x,z);
        if(y>ceiling||y<=best)continue;
        if(inside(p,(sat_vec3_t){x,y,z},ONE/32)) {
            best=y;found=1;best_attr=p->attribute;
            if(normal)*normal=p->normal;
            best_slippery=(uint8_t)is_slippery_floor(w,p);
            best_water=(uint8_t)is_water_floor(w,p);
        }
    }
    if(found) {
        *height=best;
        g_last_floor_attr=best_attr;
        if(slippery)*slippery=best_slippery;
        if(water)*water=best_water;
    }
    return found;
}
int sm64ds_floor(const sm64ds_collision_t *w,int32_t x,int32_t z,
                 int32_t ceiling,int32_t *height) {
    return sm64ds_floor_query(w,x,z,ceiling,height,0,0,0,0);
}
int sm64ds_floor_normal(const sm64ds_collision_t *w,int32_t x,int32_t z,
                        int32_t ceiling,int32_t *height,sat_vec3_t *normal) {
    uint8_t slippery=0,water=0;
    if(!normal) return 0;
    if(!sm64ds_floor_query(w,x,z,ceiling,height,normal,&slippery,&water,0)) return 0;
    return water?0:1;   /* a water surface has no usable walk normal */
}
int sm64ds_water_surface(const sm64ds_collision_t *w,int32_t x,int32_t z,
                         int32_t from,int32_t *height) {
    int bin=cell(w,x,z),found=0;
    int32_t best=INT32_MAX;
    if(bin<0||!height)return 0;
    for(uint32_t k=w->offsets[bin];k<w->offsets[bin+1];++k) {
        const sm64ds_prism_t *p=&w->prisms[w->indices[k]];
        if(p->normal.y<ONE/2||!is_water_floor(w,p)||
           x<p->min.x||x>p->max.x||z<p->min.z||z>p->max.z)continue;
        int32_t y=plane_y(p,x,z);
        if(y<from||y>=best)continue;
        /* The XZ filter above is the containment test: the water surface is
         * a slab and the generated water KCL triangles are nearly
         * degenerate, so `inside()` (which is for solid wedge prisms)
         * would only accept the prism origin. Take the lowest surface at or
         * above the query point. */
        best=y;found=1;
    }
    if(found)*height=best;
    return found;
}
int32_t sm64ds_ground_pose_lift(const sat_vec3_t *vertices,uint16_t count,
                                const sat_mat4_t *world,const sat_vec3_t *point,
                                const sat_vec3_t *normal) {
    if(!vertices || !world || !point || !normal || normal->y<=0) return 0;
    int64_t lowest=0;
    for(uint16_t i=0;i<count;++i) {
        const sat_vec3_t *v=&vertices[i];
        int64_t x=((int64_t)world->m[0]*v->x+(int64_t)world->m[1]*v->y+(int64_t)world->m[2]*v->z)/ONE+world->m[3];
        int64_t y=((int64_t)world->m[4]*v->x+(int64_t)world->m[5]*v->y+(int64_t)world->m[6]*v->z)/ONE+world->m[7];
        int64_t z=((int64_t)world->m[8]*v->x+(int64_t)world->m[9]*v->y+(int64_t)world->m[10]*v->z)/ONE+world->m[11];
        int64_t signed_height=(x-point->x)*normal->x+(y-point->y)*normal->y+(z-point->z)*normal->z;
        if(signed_height<lowest) lowest=signed_height;
    }
    if(!lowest) return 0;
    int64_t lift=(-lowest+normal->y-1)/normal->y+ONE/32;
    return lift>INT32_MAX?INT32_MAX:(int32_t)lift;
}
static int grid_index(int32_t v,int32_t origin,uint16_t n) {
    int32_t a=v-origin;
    if(a<0)return 0;
    a/=32*ONE;
    return a<n?a:n-1;
}
static sat_vec3_t g_cam_hit_normal;
void sm64ds_camera_hit_normal(sat_vec3_t *n) { if(n)*n=g_cam_hit_normal; }
static int32_t camera_test(const sm64ds_prism_t *p,const sat_vec3_t *from,
                           const sat_vec3_t *to,sat_vec3_t delta,int32_t best) {
    if((from->x<p->min.x&&to->x<p->min.x)||(from->x>p->max.x&&to->x>p->max.x)||
       (from->y<p->min.y&&to->y<p->min.y)||(from->y>p->max.y&&to->y>p->max.y)||
       (from->z<p->min.z&&to->z<p->min.z)||(from->z>p->max.z&&to->z>p->max.z))return best;
    int32_t a=dot(sub(*from,p->origin),p->normal),b=dot(sub(*to,p->origin),p->normal);
    if((a>=0&&b>=0)||(a<=0&&b<=0)||a==b)return best;
    int32_t t=(int32_t)((int64_t)a*ONE/(a-b));
    if(t>=best)return best;
    sat_vec3_t hit={from->x+mul(delta.x,t),from->y+mul(delta.y,t),from->z+mul(delta.z,t)};
    if(inside(p,hit,ONE/16)) { g_cam_hit_normal=p->normal; return t; }
    return best;
}
/* The KCL grid bins every prism into each 32-unit cell its XZ bounds (+4
 * units) touch, and spans all prisms, so the cells under the segment's XZ
 * bounding box hold every prism the segment can hit. A prism listed in
 * several of those cells is tested more than once, which cannot change the
 * minimum. Without a grid, every prism is tested. */
int32_t sm64ds_camera_fraction(const sm64ds_collision_t *w,
                               const sat_vec3_t *from,const sat_vec3_t *to) {
    int32_t best=ONE;
    sat_vec3_t delta=sub(*to,*from);
    if(w->offsets&&w->indices&&w->nx&&w->nz) {
        const int x0=grid_index(from->x<to->x?from->x:to->x,w->origin_x,w->nx);
        const int x1=grid_index(from->x<to->x?to->x:from->x,w->origin_x,w->nx);
        const int z0=grid_index(from->z<to->z?from->z:to->z,w->origin_z,w->nz);
        const int z1=grid_index(from->z<to->z?to->z:from->z,w->origin_z,w->nz);
        for(int z=z0;z<=z1;++z)
            for(int x=x0;x<=x1;++x) {
                const int bin=z*w->nx+x;
                for(uint32_t k=w->offsets[bin];k<w->offsets[bin+1];++k) {
                    const sm64ds_prism_t *p=&w->prisms[w->indices[k]];
                    if(is_water_floor(w,p))continue;   /* the camera sees through water */
                    best=camera_test(p,from,to,delta,best);
                }
            }
        return best<ONE?(best>ONE/16?best-ONE/16:ONE/32):ONE;
    }
    for(uint16_t i=0;i<w->count;++i) {
        const sm64ds_prism_t *p=&w->prisms[i];
        if(is_water_floor(w,p))continue;   /* the camera sees through water */
        if((from->x<p->min.x&&to->x<p->min.x)||(from->x>p->max.x&&to->x>p->max.x)||
           (from->y<p->min.y&&to->y<p->min.y)||(from->y>p->max.y&&to->y>p->max.y)||
           (from->z<p->min.z&&to->z<p->min.z)||(from->z>p->max.z&&to->z>p->max.z))continue;
        int32_t a=dot(sub(*from,p->origin),p->normal),b=dot(sub(*to,p->origin),p->normal);
        if((a>=0&&b>=0)||(a<=0&&b<=0)||a==b)continue;
        int32_t t=(int32_t)((int64_t)a*ONE/(a-b));
        sat_vec3_t hit={from->x+mul(delta.x,t),from->y+mul(delta.y,t),from->z+mul(delta.z,t)};
        if(t<best&&inside(p,hit,ONE/16)){best=t;g_cam_hit_normal=p->normal;}
    }
    return best<ONE?(best>ONE/16?best-ONE/16:ONE/32):ONE;
}


#define RADIUS (3*ONE)
#define HEIGHT (12*ONE)
#define STEP (2*ONE)
uint32_t sm64ds_collision_push_player(sm64ds_player_t *p,const sm64ds_collision_t *w,uint8_t ignore_ceilings) {
    uint32_t hits=0;
    for(int iteration=0;iteration<3;++iteration) {
        int bin=cell(w,p->feet.x,p->feet.z);
        if(bin<0)break;
        for(uint32_t k=w->offsets[bin];k<w->offsets[bin+1];++k) {
            const sm64ds_prism_t *t=&w->prisms[w->indices[k]];
            if(t->normal.y>=ONE/2)continue;
            if(ignore_ceilings&&t->normal.y< -ONE/2)continue;
            if(p->feet.x<t->min.x-RADIUS||p->feet.x>t->max.x+RADIUS||
               p->feet.z<t->min.z-RADIUS||p->feet.z>t->max.z+RADIUS||
               p->feet.y>t->max.y+RADIUS||p->feet.y+HEIGHT<t->min.y)continue;
            for(int s=0;s<2;++s) {
                sat_vec3_t center={p->feet.x,p->feet.y+(s?HEIGHT-RADIUS:RADIUS),p->feet.z};
                int32_t d=dot(sub(center,t->origin),t->normal);
                if(d< -RADIUS||d>=RADIUS)continue;
                sat_vec3_t point={center.x-mul(d,t->normal.x),center.y-mul(d,t->normal.y),center.z-mul(d,t->normal.z)};
                if(!inside(t,point,RADIUS/2))continue;
                int32_t push=RADIUS-d+ONE/64;
                p->feet.x+=mul(push,t->normal.x);p->feet.z+=mul(push,t->normal.z);
                if(t->normal.y< -ONE/2) {
                    p->feet.y+=mul(push,t->normal.y);
                    if(p->velocity_y>0)p->velocity_y=0;
                } else {++p->wall_hits;++hits;}
            }
        }
    }
    return hits;
}

/* Find the wall still touching the capsule after the movement substeps. */
const sm64ds_prism_t *sm64ds_collision_climb_contact(const sm64ds_collision_t *w,
                                          const sat_vec3_t *feet,sat_vec3_t input) {
    const int bin=cell(w,feet->x,feet->z);
    if(bin<0) return 0;
    const sm64ds_prism_t *wall=0;
    int32_t best=0;
    for(uint32_t k=w->offsets[bin];k<w->offsets[bin+1];++k) {
        const sm64ds_prism_t *t=&w->prisms[w->indices[k]];
        if(t->normal.y< -ONE/2 || t->normal.y>=ONE/2 ||
           t->max.y<=feet->y+STEP || t->min.y>feet->y+HEIGHT || is_water_floor(w,t)) continue;
        const int32_t into=dot(input,t->normal);
        if(into>=best) continue;
        for(int s=0;s<2;++s) {
            const sat_vec3_t center={feet->x,feet->y+(s?HEIGHT-RADIUS:RADIUS),feet->z};
            const int32_t distance=dot(sub(center,t->origin),t->normal);
            /* Wall response adds 1/64 unit of separation. */
            if(distance< -RADIUS || distance>RADIUS+ONE/8) continue;
            const sat_vec3_t point={center.x-mul(distance,t->normal.x),
                                    center.y-mul(distance,t->normal.y),
                                    center.z-mul(distance,t->normal.z)};
            if(inside(t,point,RADIUS/2)) {
                wall=t;
                best=into;
                break;
            }
        }
    }
    return wall;
}
