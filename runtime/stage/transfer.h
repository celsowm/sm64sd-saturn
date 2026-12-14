#pragma once

#include <stdint.h>

#define STAGE_HANDOFF_MAGIC 0x534D3634u

#define STAGE_ENTRANCE_DEFAULT 0u
#define STAGE_ENTRANCE_RETURN  1u
#define STAGE_ENTRANCE_INTRO   2u

typedef struct {
    uint32_t magic;
    uint8_t entrance;
    uint8_t hud_mode;
    uint8_t close_camera;
    uint8_t stars;
    uint8_t star_bits;
    uint8_t reserved;
} stage_handoff_t;
