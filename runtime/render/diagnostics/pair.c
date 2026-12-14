#include "internal.h"

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && SM64DS_DIAG_PAIR_DEPTH

static sm64ds_painter_vertex_t painter_vertex(sat_projected_vertex_t p) {
    return (sm64ds_painter_vertex_t){p.x,p.y,p.w};
}
static int diagnostic_quads_overlap(const sat_quad2_t *a,const sat_quad2_t *b) {
    /* VDP1 can cover the same pixel on shared or immediately adjacent
     * projected vertices even when the ideal triangles have zero area in
     * common. Preserve their existing ordering as well. */
    for(unsigned i=0;i<4;++i) for(unsigned j=0;j<4;++j) {
        int dx=a->x[i]-b->x[j],dy=a->y[i]-b->y[j];
        if(dx>=-1 && dx<=1 && dy>=-1 && dy<=1) return 1;
    }
    for(unsigned i=0;i<2;++i) {
        unsigned ac[3]={0,i?2:1,i?3:2};
        sm64ds_painter_vertex_t at[3];
        for(unsigned k=0;k<3;++k) at[k]=(sm64ds_painter_vertex_t){a->x[ac[k]],a->y[ac[k]],ONE};
        int64_t area=(int64_t)(at[1].x-at[0].x)*(at[2].y-at[0].y)-
            (int64_t)(at[1].y-at[0].y)*(at[2].x-at[0].x);
        if(!area) continue;
        for(unsigned j=0;j<2;++j) {
            unsigned bc[3]={0,j?2:1,j?3:2};
            sm64ds_painter_vertex_t bt[3];
            for(unsigned k=0;k<3;++k) bt[k]=(sm64ds_painter_vertex_t){b->x[bc[k]],b->y[bc[k]],ONE};
            area=(int64_t)(bt[1].x-bt[0].x)*(bt[2].y-bt[0].y)-
                (int64_t)(bt[1].y-bt[0].y)*(bt[2].x-bt[0].x);
            if(!area) continue;
            if(sm64ds_painter_compare_triangles(at,bt)!=SM64DS_PAINTER_DISJOINT) return 1;
        }
    }
    return 0;
}

/* Test pairwise body/ground ordering without claiming correctness against
 * walls or other actor faces. Only selected ground triangles are examined. */
static void diagnostic_pair_depth(uint16_t ground_first,uint16_t ground_end,
                                  uint16_t actor_first,uint16_t actor_end,uint16_t actor_head_end) {
    if(scene.faces.projected_entries) return;
    /* The experiment is bounded so it does not allocate a variable-size
     * stack array from a user-supplied diagnostic setting. */
    if(SM64DS_DIAG_FAR_DEPTH_COUNT>32) return;
    struct candidate { sm64ds_painter_vertex_t p[3];uint16_t queue;int x0,x1,y0,y1; } ground[32];
    unsigned ground_count=0;
    for(uint32_t g=SM64DS_DIAG_FAR_DEPTH_FIRST;
        g<(uint32_t)SM64DS_DIAG_FAR_DEPTH_FIRST+SM64DS_DIAG_FAR_DEPTH_COUNT && g<CF;++g) {
        const uint16_t *gi=&ci[g*4u];
        if(gi[2]!=gi[3]) continue;
        for(uint16_t q=ground_first;q<ground_end;++q) {
            sat_scene3d_face_t *entry=&scene.faces.entries[q];
            if(!entry->projected_safe) continue;
            unsigned k;
            for(k=0;k<4;++k)
                if(entry->projected.x[k]!=cp[gi[k]].x || entry->projected.y[k]!=cp[gi[k]].y) break;
            if(k!=4) continue;
            struct candidate *c=&ground[ground_count++];c->queue=q;
            for(k=0;k<3;++k) c->p[k]=painter_vertex(cp[gi[k]]);
            c->x0=c->x1=c->p[0].x;c->y0=c->y1=c->p[0].y;
            for(k=1;k<3;++k) {
                if(c->p[k].x<c->x0)c->x0=c->p[k].x;
                if(c->p[k].x>c->x1)c->x1=c->p[k].x;
                if(c->p[k].y<c->y0)c->y0=c->p[k].y;
                if(c->p[k].y>c->y1)c->y1=c->p[k].y;
            }
            break;
        }
    }
    uint16_t cursor=actor_first;
    for(uint16_t f=0;f<F;++f) {
        if(cursor==actor_end) break;
        const uint16_t *ai=&indices[(uint32_t)f*4];
        sat_scene3d_face_t *entry=&scene.faces.entries[cursor];
        unsigned k;
        for(k=0;k<4;++k)
            if(entry->projected.x[k]!=body_proj[ai[k]].x || entry->projected.y[k]!=body_proj[ai[k]].y) break;
        if(k!=4) continue;
        uint16_t aq=cursor++;
        if(!entry->projected_safe) continue;
        uint32_t proposed=scene.faces.keys[aq]&0xffffffu;
        int valid=1,changed=0;
        for(unsigned g=0;g<ground_count && valid;++g) {
            struct candidate *c=&ground[g];uint16_t gq=c->queue;
            if((scene.faces.keys[gq]>>24)!=(scene.faces.keys[aq]>>24)) continue;
            uint32_t ground_depth=scene.faces.keys[gq]&0xffffffu;
            uint32_t actor_depth=scene.faces.keys[aq]&0xffffffu;
            /* This actor face already sorts sufficiently after this ground;
             * moving it even nearer cannot cross this ground's key. */
            if(actor_depth<ground_depth && ground_depth-actor_depth>=16384u) continue;
            for(unsigned tri=0;tri<2;++tri) {
                unsigned corners[3]={0,tri?2:1,tri?3:2};
                sm64ds_painter_vertex_t body[3];
                for(unsigned k=0;k<3;++k) body[k]=painter_vertex(body_proj[ai[corners[k]]]);
                int x0=body[0].x,x1=x0,y0=body[0].y,y1=y0;
                for(unsigned k=1;k<3;++k) {
                    if(body[k].x<x0)x0=body[k].x;
                    if(body[k].x>x1)x1=body[k].x;
                    if(body[k].y<y0)y0=body[k].y;
                    if(body[k].y>y1)y1=body[k].y;
                }
                if(x1<c->x0 || x0>c->x1 || y1<c->y0 || y0>c->y1) continue;
                int64_t area=(int64_t)(body[1].x-body[0].x)*(body[2].y-body[0].y)-
                    (int64_t)(body[1].y-body[0].y)*(body[2].x-body[0].x);
                if(!area) continue;
                sm64ds_painter_relation_t relation=sm64ds_painter_compare_triangles(c->p,body);
                if(relation==SM64DS_PAINTER_DISJOINT) continue;
                if(relation!=SM64DS_PAINTER_A_BEHIND) { valid=0;break; }
                /* Wider than the painter's typical depth bucket; this is a
                 * diagnostic bias, not a proof about intervening geometry. */
                uint32_t target=ground_depth>16384u?ground_depth-16384u:0;
                if(target<proposed) { proposed=target;changed=1; }
            }
        }
        if(valid && changed) {
            /* Preserve the existing ordering against overlapping body/head
             * queue entries. Bounding boxes are deliberately conservative. */
            int x0=entry->projected.x[0],x1=x0,y0=entry->projected.y[0],y1=y0;
            for(unsigned j=1;j<4;++j) {
                if(entry->projected.x[j]<x0)x0=entry->projected.x[j];
                if(entry->projected.x[j]>x1)x1=entry->projected.x[j];
                if(entry->projected.y[j]<y0)y0=entry->projected.y[j];
                if(entry->projected.y[j]>y1)y1=entry->projected.y[j];
            }
            uint32_t old=scene.faces.keys[aq]&0xffffffu;
            for(uint16_t q=actor_first;q<actor_head_end;++q) {
                if(q==aq || (scene.faces.keys[q]>>24)!=(scene.faces.keys[aq]>>24)) continue;
                uint32_t other=scene.faces.keys[q]&0xffffffu;
                /* The SDK's bucket sort can reorder keys that are close
                 * without the exact keys crossing. Include a conservative
                 * margin while this experiment lacks its bucket metadata. */
                uint32_t lower=proposed>32768u?proposed-32768u:0;
                uint32_t upper=old<0xfffffeu-32768u?old+32768u:0xfffffeu;
                if(other<lower || other>upper) continue;
                sat_quad2_t *quad=&scene.faces.entries[q].projected;
                int ox0=quad->x[0],ox1=ox0,oy0=quad->y[0],oy1=oy0;
                for(unsigned j=1;j<4;++j) {
                    if(quad->x[j]<ox0)ox0=quad->x[j];
                    if(quad->x[j]>ox1)ox1=quad->x[j];
                    if(quad->y[j]<oy0)oy0=quad->y[j];
                    if(quad->y[j]>oy1)oy1=quad->y[j];
                }
                if(ox1>=x0-1 && ox0<=x1+1 && oy1>=y0-1 && oy0<=y1+1 &&
                   diagnostic_quads_overlap(&entry->projected,quad)) { valid=0;break; }
            }
            if(valid) scene.faces.keys[aq]=(scene.faces.keys[aq]&0xff000000u)|proposed;
        }
    }
}

void render_diag_pair_algorithm(uint16_t ground_first,uint16_t ground_end,uint16_t actor_first,uint16_t actor_end,uint16_t actor_head_end) { diagnostic_pair_depth(ground_first,ground_end,actor_first,actor_end,actor_head_end); }
#endif
