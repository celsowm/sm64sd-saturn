#pragma once

#include <stdint.h>
#include <saturn/scene.h>

typedef struct {
    uint8_t count;
    const uint16_t *face_first;
    const uint16_t *face_count;
    const uint16_t *vertex_first;
    const uint16_t *vertex_count;
    const sat_aabb3_t *bounds;
    const uint8_t *support_segments;
    const uint8_t *water_layers;
} stage_chunks_data_t;
