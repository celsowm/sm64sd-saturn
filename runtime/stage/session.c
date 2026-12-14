#include "session.h"

#include <saturn/exec.h>
#include "transfer.h"
#include "../ui/hud.h"

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif

uint8_t stage_session_begin(const stage_session_context_t *c) {
    if (!c || !c->stage || !c->stage->entrances || !c->stage->entrance_count ||
        !c->player || !c->spawn_floor_ceiling || !c->spawn_yaw ||
        !c->spawn_facing || !c->close_camera || !c->stars || !c->star_bits)
        return 0u;

    const stage_entrance_t *entrances=c->stage->entrances;
    c->player->spawn.x=entrances[0].x;
    c->player->spawn.z=entrances[0].z;
    *c->spawn_floor_ceiling=entrances[0].floor_ceiling;
    *c->spawn_yaw=entrances[0].yaw;
    *c->spawn_facing=entrances[0].facing;

#if SM64DS_VISUAL_DIAGNOSTICS
    return 0u;
#else
    stage_handoff_t handoff={0};
    uint32_t handoff_bytes=0u;
    const uint8_t valid=(uint8_t)(sat_exec_arg(&handoff,sizeof(handoff),&handoff_bytes)==SAT_OK &&
        handoff_bytes==sizeof(handoff) && handoff.magic==STAGE_HANDOFF_MAGIC);
    if (!valid) return 0u;

    sm64ds_hud_set_mode(handoff.hud_mode);
    *c->close_camera=handoff.close_camera?1:0;
    *c->stars=handoff.stars;
    *c->star_bits=handoff.star_bits;
    if (handoff.entrance!=STAGE_ENTRANCE_INTRO &&
        handoff.entrance<c->stage->entrance_count) {
        const stage_entrance_t *entrance=&entrances[handoff.entrance];
        c->player->spawn.x=entrance->x;
        c->player->spawn.z=entrance->z;
        *c->spawn_floor_ceiling=entrance->floor_ceiling;
        *c->spawn_yaw=entrance->yaw;
        *c->spawn_facing=entrance->facing;
    }
    return (uint8_t)(handoff.entrance==STAGE_ENTRANCE_INTRO);
#endif
}
