#include "internal.h"

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && SM64DS_DIAG_GEOMETRIC_DEPTH

static sm64ds_painter_vertex_t painter_vertex(sat_projected_vertex_t p) {
    return (sm64ds_painter_vertex_t){p.x,p.y,p.w};
}
/* Conservative diagnostic prototype: compare the ground triangle against
 * both triangles of every actor face whose screen bounds overlap it.  Using
 * even back-facing actor triangles may reject a safe adjustment. */
static int diagnostic_actor_depth(const sm64ds_painter_vertex_t ground[3],
        const sat_projected_vertex_t *p,const uint16_t *idx,uint16_t count,
        uint32_t *required_depth,int *overlap) {
    int gx0=ground[0].x,gx1=gx0,gy0=ground[0].y,gy1=gy0;
    for(unsigned k=1;k<3;++k) {
        if(ground[k].x<gx0) gx0=ground[k].x;
        if(ground[k].x>gx1) gx1=ground[k].x;
        if(ground[k].y<gy0) gy0=ground[k].y;
        if(ground[k].y>gy1) gy1=ground[k].y;
    }
    for(uint16_t f=0;f<count;++f) {
        const uint16_t *is=&idx[(uint32_t)f*4];
        int64_t sum=0;
        for(unsigned k=0;k<4;++k) sum+=p[is[k]].w;
        if(sum<=0) continue;
        for(unsigned tri=0;tri<2;++tri) {
            unsigned corners[3]={0,tri?2:1,tri?3:2};
            sm64ds_painter_vertex_t b[3];
            for(unsigned k=0;k<3;++k) b[k]=painter_vertex(p[is[corners[k]]]);
            int minx=b[0].x,maxx=minx,miny=b[0].y,maxy=miny;
            for(unsigned k=1;k<3;++k) {
                if(b[k].x<minx) minx=b[k].x;
                if(b[k].x>maxx) maxx=b[k].x;
                if(b[k].y<miny) miny=b[k].y;
                if(b[k].y>maxy) maxy=b[k].y;
            }
            if(maxx<gx0 || minx>gx1 || maxy<gy0 || miny>gy1) continue;
            int64_t area=(int64_t)(b[1].x-b[0].x)*(b[2].y-b[0].y)-
                         (int64_t)(b[1].y-b[0].y)*(b[2].x-b[0].x);
            if(!area) continue;
            sm64ds_painter_relation_t relation=sm64ds_painter_compare_triangles(ground,b);
            if(relation==SM64DS_PAINTER_DISJOINT) continue;
            if(relation!=SM64DS_PAINTER_A_BEHIND) return 0;
            *overlap=1;
            uint32_t depth=(uint32_t)(sum/64);
            if(depth>=0xfffffeu) return 0;
            if(depth+1>*required_depth) *required_depth=depth+1;
        }
    }
    return 1;
}

static void diagnostic_geometric_depth(uint16_t first,uint16_t end) {
    if(scene.faces.projected_entries) return;
    for(uint32_t face=SM64DS_DIAG_FAR_DEPTH_FIRST;
        face<(uint32_t)SM64DS_DIAG_FAR_DEPTH_FIRST+SM64DS_DIAG_FAR_DEPTH_COUNT && face<CF;
        ++face) {
        const uint16_t *is=&ci[face*4u];
        if(is[2]!=is[3]) continue;
        sm64ds_painter_vertex_t ground[3];
        for(unsigned k=0;k<3;++k) ground[k]=painter_vertex(cp[is[k]]);
        uint32_t depth=0;int overlap=0;
        if((SM64DS_DIAG_OBJECTS&4) && !diagnostic_actor_depth(ground,body_proj,indices,F,&depth,&overlap)) continue;
        if((SM64DS_DIAG_OBJECTS&8) && !diagnostic_actor_depth(ground,hp,hi,HF,&depth,&overlap)) continue;
        if(!overlap) continue;
        for(uint16_t q=first;q<end;++q) {
            sat_scene3d_face_t *entry=&scene.faces.entries[q];
            if(!entry->projected_safe) continue;
            unsigned k;
            for(k=0;k<4;++k)
                if(entry->projected.x[k]!=cp[is[k]].x || entry->projected.y[k]!=cp[is[k]].y) break;
            if(k==4) {
                if((scene.faces.keys[q]&0xffffffu)<depth)
                    scene.faces.keys[q]=(scene.faces.keys[q]&0xff000000u)|depth;
                break;
            }
        }
    }
}

void render_diag_geometric_algorithm(uint16_t first,uint16_t end) { diagnostic_geometric_depth(first,end); }
#endif
