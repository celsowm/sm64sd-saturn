#include "actors/actor.h"

#include <saturn/core.h>
#include <saturn/math2d.h>
#include <saturn/model3d.h>
#include "render/bindings.h"

#define ONE SAT_FX16_ONE

sat_result_t sm64ds_actor_world_scaled(sm64ds_actor_kind_t* k,uint32_t i,
                                        int32_t scale) {
    sat_model_transform3d_t tr;
    sat_model_transform3d_identity(&tr);
    tr.position=k->pos[i];
    tr.rotation_deg.y=(int32_t)k->yaw_live[i]*ONE;
    tr.scale.x=tr.scale.y=tr.scale.z=scale;
    return sat_model_transform3d_matrix(&tr,&k->worlds[i]);
}

sat_result_t sm64ds_actor_kind_init(sm64ds_actor_kind_t* k) {
    const sm64ds_background_buffers_t buffers={k->v,k->idx,k->tex,k->mat,k->fm,
                                                k->vcap,k->fcap,k->tcap};
    sat_result_t result=sm64ds_background_init(&k->prop,k->model,&buffers);
    if(result!=SAT_OK) return result;
    k->prop.instance.pass=SM64DS_ACTOR_PASS;
    k->prop.instance.cull_backfaces=k->one_sided?SAT_SCENE3D_CULL_SCREEN:0;
    if (k->acap == 0) k->acap = k->count;
    k->live = k->count;
    for(uint32_t i=0;i<k->count;++i) {
        k->pos[i]=k->positions[i];
        k->yaw_live[i]=k->yaw_deg[i];
        k->st[i]=SM64DS_ACTOR_IDLE;
        k->tm[i]=0;
        if(k->behavior==SM64DS_ACTOR_STAR) k->st[i]=SM64DS_ACTOR_HIDDEN;
        result=sm64ds_actor_world_scaled(k,i,ONE);
        if(result!=SAT_OK) return result;
    }
    /* Spawn slots start hidden at the first placement's spot. */
    for(uint32_t i=k->count;i<k->acap;++i) {
        k->pos[i]=k->count?k->positions[0]:(sat_vec3_t){0,0,0};
        k->yaw_live[i]=0;
        k->st[i]=SM64DS_ACTOR_HIDDEN;
        k->tm[i]=0;
    }
    if(k->init) k->init(k);
    return render_instance_bind(&k->prop.instance,k->prog,&k->programs,&k->binding);
}

/* Rebuild billboard vertices in the camera plane, then transform the offsets
 * back into the actor mesh's local space. */
static void actor_billboard(sm64ds_actor_kind_t* k,uint32_t i,
                            const sat_vec3_t* view) {
    if(!k->bb_count || (!view->x && !view->z)) return;
    const int32_t* m=k->worlds[i].m;
    sat_vec3_t right={-view->z,0,view->x},up;
    sat_vec3_normalize(&right,&right);
    sat_vec3_cross(&up,&right,view);
    for(uint16_t b=0;b<k->bb_count;++b) {
        const int32_t ox=k->bb_offset[2u*b],oy=k->bb_offset[2u*b+1u];
        const int32_t wx=sat_fx16_mul(right.x,ox)+sat_fx16_mul(up.x,oy);
        const int32_t wy=sat_fx16_mul(right.y,ox)+sat_fx16_mul(up.y,oy);
        const int32_t wz=sat_fx16_mul(right.z,ox)+sat_fx16_mul(up.z,oy);
        const sat_vec3_t pivot=k->bb_pivot[b];
        k->v[k->bb_index[b]]=(sat_vec3_t){
            pivot.x+sat_fx16_mul(m[0],wx)+sat_fx16_mul(m[4],wy)+sat_fx16_mul(m[8],wz),
            pivot.y+sat_fx16_mul(m[1],wx)+sat_fx16_mul(m[5],wy)+sat_fx16_mul(m[9],wz),
            pivot.z+sat_fx16_mul(m[2],wx)+sat_fx16_mul(m[6],wy)+sat_fx16_mul(m[10],wz)};
    }
}

sat_result_t sm64ds_actor_kind_submit(
    sm64ds_actor_kind_t* k,sat_scene_t* scene,const sat_vec3_t* eye,
    const sat_vec3_t* fwd,const sat_vec3_t* right,uint32_t face_limit,
    const sat_vec3_t* player_feet,uint16_t player_height,const sat_vec3_t* view,
    uint32_t visible_areas) {
    k->drawn=0;
    if(k->behavior==SM64DS_ACTOR_BOSS && k->hp_left==0 && !k->defeated && k->hp)
        k->hp_left=k->hp;
    for(uint32_t i=0;i<k->live;++i) {
        if(k->st[i]==SM64DS_ACTOR_DEAD || k->st[i]==SM64DS_ACTOR_HIDDEN) continue;
        if(i<k->count && k->area && k->area[i]<32u && !(visible_areas&(1u<<k->area[i]))) continue;
        if(k->st[i]==SM64DS_ACTOR_FUSE && (k->tm[i]&8u)) continue;
        const sat_vec3_t pos=k->pos[i];
        if(player_feet) {
            const int32_t dy=pos.y-player_feet->y;
            if(dy>(int32_t)player_height+24*ONE || dy< -24*ONE) continue;
        }
        const int32_t dx=pos.x-eye->x,dz=pos.z-eye->z;
        const int32_t depth=sat_fx16_mul(dx,fwd->x)+sat_fx16_mul(dz,fwd->z);
        if(depth<2*ONE || depth>(int32_t)k->max_depth*ONE) continue;
        const int32_t lateral=sat_fx16_mul(dx,right->x)+sat_fx16_mul(dz,right->z);
        if(sat_fx16_abs(lateral)>depth+16*ONE) continue;
        if(scene->faces.count+k->fcap>face_limit) continue;
        k->prop.world=k->worlds[i];
        if(view) actor_billboard(k,i,view);
        const sat_result_t result=sat_scene_submit_instance(
            scene,&k->prop.instance,SAT_SCENE3D_SLOT_INHERIT,k->proj,k->w);
        if(result!=SAT_OK) return result;
        ++k->drawn;
    }
    return SAT_OK;
}
