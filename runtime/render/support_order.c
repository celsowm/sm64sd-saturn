#include "support_order.h"
#include <limits.h>
#include <saturn/math3d.h>

#define ONE SAT_FX16_ONE

static void init_segment_plane_ends(const render_support_order_context_t *c,
                                    render_support_order_state_t *s) {
    if (!c || !s || !s->segment_plane_end || !c->plane_segments ||
        !c->segment_count || c->segment_count>255u)
        return;
    for (uint8_t i=0;i<c->segment_count;++i) s->segment_plane_end[i]=0;
    for (uint32_t i=0;i<c->plane_count;++i) {
        const uint8_t segment=c->plane_segments[i];
        if (segment<c->segment_count) s->segment_plane_end[segment]=(uint16_t)(i+1u);
    }
    for (uint32_t i=1;i<c->plane_count;++i) {
        if (c->plane_segments[i]<c->plane_segments[i-1u]) {
            for (uint8_t segment=0;segment<c->segment_count;++segment)
                s->segment_plane_end[segment]=0;
            break;
        }
    }
    s->segment_plane_end_ready=1u;
}

void render_support_order_apply(const render_support_order_context_t *c,
                                render_support_order_state_t *s) {
    if (!c || !c->scene || !c->feet || !c->camera_eye || !c->support_pushed ||
        !c->world_vertices || !c->world_projected || !c->face_indices ||
        !c->plane_faces || !c->plane_normals || !c->body_projected ||
        !c->head_projected || !c->segment_count || c->segment_count>255u) return;
    *c->support_pushed=0;
    if (c->actor_first>=c->actor_end) return;

    const uint8_t group=c->actor_group;
    uint32_t actor_max=0;
    int has_actor=0;
    for (uint16_t q=c->actor_first;q<c->actor_end;++q) {
        const uint32_t key=c->scene->faces.keys[q];
        if ((key>>24)==group) {
            const uint32_t depth=key&0xffffffu;
            if (depth>actor_max) actor_max=depth;
            has_actor=1;
        }
    }
    if (!has_actor) return;

    /* Keep Mario's shadow ahead of every body face that shares its depth. */
    if (c->shadow_first<c->actor_first) {
        const uint32_t key=c->scene->faces.keys[c->shadow_first];
        if ((key>>24)==group) {
            const uint32_t shadow_depth=actor_max<0xfffffdu?actor_max+1u:actor_max;
            c->scene->faces.keys[c->shadow_first]=((uint32_t)group<<24)|shadow_depth;
        }
    }

    int ax0=32767,ax1=-32768,ay0=32767,ay1=-32768;
    for (uint16_t v=0;v<c->body_vertex_count;++v) {
        const sat_projected_vertex_t *p=&c->body_projected[v];
        if (p->w>0) {
            if (p->x<ax0) ax0=p->x;
            if (p->x>ax1) ax1=p->x;
            if (p->y<ay0) ay0=p->y;
            if (p->y>ay1) ay1=p->y;
        }
    }
    for (uint16_t v=0;v<c->head_vertex_count;++v) {
        const sat_projected_vertex_t *p=&c->head_projected[v];
        if (p->w>0) {
            if (p->x<ax0) ax0=p->x;
            if (p->x>ax1) ax1=p->x;
            if (p->y<ay0) ay0=p->y;
            if (p->y>ay1) ay1=p->y;
        }
    }
    if (ax0>ax1 || ay0>ay1) return;
    if (c->skip_empty_segments && s && s->segment_plane_end && !s->segment_plane_end_ready)
        init_segment_plane_ends(c,s);

    for (uint32_t scan=0;scan<c->plane_count;++scan) {
        const uint8_t segment=c->plane_segments?c->plane_segments[scan]:0u;
        if (segment>=c->segment_count ||
            (c->use_visibility_mask && !(c->visible_segment_mask&(1u<<segment)))) continue;
        const uint16_t qfirst=c->segment_queue_first?c->segment_queue_first[segment]:c->castle_first;
        const uint16_t qend=c->segment_queue_end?c->segment_queue_end[segment]:c->castle_end;
        if (qfirst>=qend) {
            if (c->skip_empty_segments && s && s->segment_plane_end &&
                s->segment_plane_end[segment]>scan+1u)
                scan=s->segment_plane_end[segment]-1u;
            continue;
        }
        const uint16_t vbase=c->segment_vertex_first?c->segment_vertex_first[segment]:0u;
        const uint32_t face=c->plane_faces[scan];
        if (face>=c->face_count) continue;
        const uint16_t *face_indices=&c->face_indices[face*4u];
        const uint16_t i0=(uint16_t)(vbase+face_indices[0]);
        const uint16_t i1=(uint16_t)(vbase+face_indices[1]);
        const uint16_t i2=(uint16_t)(vbase+face_indices[2]);
        const uint16_t i3=(uint16_t)(vbase+face_indices[3]);
        if (c->world_projected[i0].w<=0 || c->world_projected[i1].w<=0 ||
            c->world_projected[i2].w<=0 || c->world_projected[i3].w<=0) continue;
        const uint16_t idx[4]={i0,i1,i2,i3};
        int x0=c->world_projected[i0].x,x1=x0;
        int y0=c->world_projected[i0].y,y1=y0;
        int64_t sum=c->world_projected[i0].w;
        for (unsigned k=1;k<4;++k) {
            const sat_projected_vertex_t *p=&c->world_projected[idx[k]];
            if (p->x<x0) x0=p->x;
            if (p->x>x1) x1=p->x;
            if (p->y<y0) y0=p->y;
            if (p->y>y1) y1=p->y;
            sum+=p->w;
        }
        if (x1<ax0-2 || x0>ax1+2 || y1<ay0-2 || y0>ay1+2) continue;
        int64_t depth=sum>0?(sum>>6):0;
        if (depth>0xfffffe) depth=0xfffffe;
        if ((uint32_t)depth>=actor_max) continue;

        const sat_vec3_t n=c->plane_normals[scan];
        const sat_vec3_t p=c->world_vertices[i0];
        const int64_t plane=(int64_t)p.x*n.x+(int64_t)p.y*n.y+(int64_t)p.z*n.z;
        const int64_t cam_side=(int64_t)c->camera_eye->x*n.x+
            (int64_t)c->camera_eye->y*n.y+(int64_t)c->camera_eye->z*n.z-plane;
        if (cam_side<=((int64_t)ONE*ONE/256)) continue;
        const int64_t foot_side=(int64_t)c->feet->x*n.x+
            (int64_t)c->feet->y*n.y+(int64_t)c->feet->z*n.z-plane;
        if (foot_side<-((int64_t)ONE*ONE*3/4)) continue;
        const int64_t torso_side=foot_side+(int64_t)(4*ONE)*n.y;
        if (torso_side<=0) continue;

        const uint32_t expected_key=((uint32_t)group<<24)|(uint32_t)depth;
        for (uint16_t q=qfirst;q<qend;++q) {
            if (c->scene->faces.keys[q]!=expected_key) continue;
            sat_scene3d_face_t expanded;
            if (sat_scene3d_faces_get(&c->scene->faces,q,&expanded)!=SAT_OK) continue;
            unsigned k;
            for (k=0;k<4;++k)
                if (expanded.projected.x[k]!=c->world_projected[idx[k]].x ||
                    expanded.projected.y[k]!=c->world_projected[idx[k]].y) break;
            if (k==4) {
                const uint32_t pushed=actor_max<0xfffffcu?actor_max+2u:actor_max;
                c->scene->faces.keys[q]=((uint32_t)group<<24)|pushed;
                ++*c->support_pushed;
                break;
            }
        }
    }

    /* Near-clipped floor and slope faces use exact world corners as a fallback. */
    if (c->scene->faces.clipped_faces>0u) {
        const uint32_t pushed_key=((uint32_t)group<<24)|
            (actor_max<0xfffffcu?actor_max+2u:actor_max);
        const int32_t sx0=(c->camera_eye->x<c->feet->x?c->camera_eye->x:c->feet->x)-12*ONE;
        const int32_t sx1=(c->camera_eye->x>c->feet->x?c->camera_eye->x:c->feet->x)+12*ONE;
        const int32_t sz0=(c->camera_eye->z<c->feet->z?c->camera_eye->z:c->feet->z)-12*ONE;
        const int32_t sz1=(c->camera_eye->z>c->feet->z?c->camera_eye->z:c->feet->z)+12*ONE;
        const uint8_t segment_count=c->segment_bounds?c->segment_count:1u;
        for (uint8_t segment=0;segment<segment_count;++segment) {
            uint16_t first=c->segment_queue_first?c->segment_queue_first[segment]:c->castle_first;
            uint16_t end=c->segment_queue_end?c->segment_queue_end[segment]:c->castle_end;
            if (first>=end || (c->use_visibility_mask &&
                               !(c->visible_segment_mask&(1u<<segment)))) continue;
            if (c->segment_bounds) {
                const sat_aabb3_t *b=&c->segment_bounds[segment];
                if ((int64_t)b->center.x+b->half.x<sx0 ||
                    (int64_t)b->center.x-b->half.x>sx1 ||
                    (int64_t)b->center.z+b->half.z<sz0 ||
                    (int64_t)b->center.z-b->half.z>sz1) continue;
            }
            for (uint16_t q=first;q<end;++q) {
                const uint32_t key=c->scene->faces.keys[q];
                if ((key>>24)!=group || (key&0xffffffu)>=actor_max) continue;
                const sat_scene3d_face_t *full=sat_scene3d_faces_full(&c->scene->faces,q);
                if (!full || full->projected_safe) continue;
                int32_t min_x=full->world.v[0].x,max_x=min_x;
                int32_t min_y=full->world.v[0].y,max_y=min_y;
                int32_t min_z=full->world.v[0].z,max_z=min_z;
                for (unsigned k=1;k<4;++k) {
                    const int32_t x=full->world.v[k].x,y=full->world.v[k].y,z=full->world.v[k].z;
                    if (x<min_x) min_x=x;
                    if (x>max_x) max_x=x;
                    if (y<min_y) min_y=y;
                    if (y>max_y) max_y=y;
                    if (z<min_z) min_z=z;
                    if (z>max_z) max_z=z;
                }
                if (c->camera_eye->y<=max_y+ONE/4 || c->feet->y+ONE/2<max_y) continue;
                if (max_x<sx0 || min_x>sx1 || max_z<sz0 || min_z>sz1) continue;
                c->scene->faces.keys[q]=pushed_key;
                ++*c->support_pushed;
            }
        }
    }

    /* Optional room-zero decals (the 1F sun carpet) retain their floor bias. */
    if (!c->floor_decals || !c->floor_decal_count ||
        (c->use_visibility_mask && !(c->visible_segment_mask&1u))) return;
    const uint16_t vbase=c->segment_vertex_first?c->segment_vertex_first[0]:0u;
    const uint32_t pushed_key=((uint32_t)group<<24)|
        (actor_max<0xfffffcu?actor_max+2u:actor_max);
    for (uint16_t d=0;d<c->floor_decal_count;++d) {
        const uint32_t face=c->floor_decals[d];
        if (face>=c->face_count) continue;
        const uint16_t *face_indices=&c->face_indices[face*4u];
        const uint16_t idx[4]={(uint16_t)(vbase+face_indices[0]),
            (uint16_t)(vbase+face_indices[1]),(uint16_t)(vbase+face_indices[2]),
            (uint16_t)(vbase+face_indices[3])};
        if (c->world_projected[idx[0]].w<=0 || c->world_projected[idx[1]].w<=0 ||
            c->world_projected[idx[2]].w<=0 || c->world_projected[idx[3]].w<=0) continue;
        int64_t sum=(int64_t)c->world_projected[idx[0]].w+c->world_projected[idx[1]].w+
            c->world_projected[idx[2]].w+c->world_projected[idx[3]].w;
        int64_t depth=sum>0?(sum>>6):0;
        if (depth>0xfffffe) depth=0xfffffe;
        const uint32_t expected_key=((uint32_t)group<<24)|(uint32_t)depth;
        for (uint16_t q=c->castle_first;q<c->castle_end;++q) {
            const uint32_t key=c->scene->faces.keys[q];
            if (key!=expected_key && key!=pushed_key) continue;
            sat_scene3d_face_t expanded;
            if (sat_scene3d_faces_get(&c->scene->faces,q,&expanded)!=SAT_OK) continue;
            unsigned k;
            for (k=0;k<4;++k)
                if (expanded.projected.x[k]!=c->world_projected[idx[k]].x ||
                    expanded.projected.y[k]!=c->world_projected[idx[k]].y) break;
            if (k!=4) continue;
            if (key==pushed_key) {
                const uint32_t decal_depth=actor_max<0xfffffdu?actor_max+1u:actor_max;
                c->scene->faces.keys[q]=((uint32_t)group<<24)|decal_depth;
            } else {
                uint32_t biased=depth>49152?(uint32_t)(depth-49152):0u;
                if (biased<=actor_max) {
                    int x0=c->world_projected[idx[0]].x,x1=x0;
                    int y0=c->world_projected[idx[0]].y,y1=y0;
                    for (unsigned j=1;j<4;++j) {
                        const sat_projected_vertex_t *p=&c->world_projected[idx[j]];
                        if (p->x<x0) x0=p->x;
                        if (p->x>x1) x1=p->x;
                        if (p->y<y0) y0=p->y;
                        if (p->y>y1) y1=p->y;
                    }
                    if (x1>=ax0-2 && x0<=ax1+2 && y1>=ay0-2 && y0<=ay1+2)
                        biased=actor_max<0xfffffdu?actor_max+1u:actor_max;
                }
                c->scene->faces.keys[q]=((uint32_t)group<<24)|biased;
            }
            break;
        }
    }
}
