#pragma once

#include <stdint.h>
#include <saturn/scene.h>
#include "../stage/intro.h"

void sm64ds_lakitu_init(void);
void sm64ds_lakitu_update(const stage_intro_frame_t *frame);
void sm64ds_lakitu_submit(sat_scene_t *scene);
uint32_t sm64ds_lakitu_vram_bytes(void);
uint16_t sm64ds_lakitu_frame_count(void);
