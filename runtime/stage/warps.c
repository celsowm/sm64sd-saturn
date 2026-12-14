#include "warps.h"

const stage_warp_t *stage_warp_find(const stage_desc_t *stage,
                                    const int32_t position[3],
                                    uint8_t grounded, uint32_t ticks) {
    if (!stage || !stage->warps || !position || ticks<=45u) return 0;
    for (uint32_t i=0;i<stage->warp_count;++i) {
        const stage_warp_t *warp=&stage->warps[i];
        if (position[0]<warp->min[0] || position[0]>warp->max[0] ||
            position[1]<warp->min[1] || position[1]>warp->max[1] ||
            position[2]<warp->min[2] || position[2]>warp->max[2] ||
            (warp->needs_air && grounded)) continue;
        return warp;
    }
    return 0;
}
