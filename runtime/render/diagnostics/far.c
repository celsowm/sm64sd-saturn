#include "internal.h"

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0 && !(SM64DS_DIAG_SUPPORT_DEPTH || SM64DS_DIAG_PAIR_DEPTH || SM64DS_DIAG_GEOMETRIC_DEPTH)
/* Experiment only: use the farthest corner as a face's painter depth.  It
 * is intentionally restricted to selected render-face IDs; this does not
 * establish that a face is behind an actor over their screen intersection. */
static void diagnostic_far_depth(uint16_t first,uint16_t end) {
    if(scene.faces.projected_entries) return;
    for(uint32_t face=SM64DS_DIAG_FAR_DEPTH_FIRST;
        face<(uint32_t)SM64DS_DIAG_FAR_DEPTH_FIRST+SM64DS_DIAG_FAR_DEPTH_COUNT && face<CF;
        ++face) {
        const uint16_t *index=&ci[face*4u];
        int32_t depth=0;
        for(unsigned c=0;c<4;++c) if(cp[index[c]].w>depth) depth=cp[index[c]].w;
        uint32_t key_depth=(uint32_t)depth/16u;
        if(key_depth>0xfffffeu) key_depth=0xfffffeu;
        for(uint16_t q=first;q<end;++q) {
            sat_scene3d_face_t *entry=&scene.faces.entries[q];
            if(!entry->projected_safe) continue;
            unsigned c;
            for(c=0;c<4;++c)
                if(entry->projected.x[c]!=cp[index[c]].x || entry->projected.y[c]!=cp[index[c]].y) break;
            if(c==4) {
                scene.faces.keys[q]=(scene.faces.keys[q]&0xff000000u)|key_depth;
                break;
            }
        }
    }
}
void render_diag_far_algorithm(uint16_t first,uint16_t end) { diagnostic_far_depth(first,end); }
#endif
