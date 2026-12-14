#pragma once

#include <saturn/scene.h>
#include "intro.h"

void stage_intro_props_init(void);
void stage_intro_props_update(const stage_intro_frame_t *frame);
void stage_intro_props_submit(sat_scene_t *scene);
uint32_t stage_intro_props_vram_bytes(void);
uint16_t stage_intro_props_frame_count(void);
