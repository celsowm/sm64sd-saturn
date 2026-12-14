#include "chunks.h"

int render_chunk_outside_radius(const sat_aabb3_t *bounds,
                                const sat_vec3_t *eye,
                                int32_t radius) {
    if (!bounds || !eye || radius<=0) return 0;
    int32_t dx=(eye->x>bounds->center.x?eye->x-bounds->center.x:
                bounds->center.x-eye->x)-bounds->half.x;
    int32_t dz=(eye->z>bounds->center.z?eye->z-bounds->center.z:
                bounds->center.z-eye->z)-bounds->half.z;
    if (dx<0) dx=0;
    if (dz<0) dz=0;
    dx>>=16;
    dz>>=16;
    return dx*dx+dz*dz>radius*radius;
}
