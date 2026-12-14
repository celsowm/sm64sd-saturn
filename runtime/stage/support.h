#pragma once

#include <stdint.h>
#include <saturn/math3d.h>

typedef struct {
    uint16_t plane_count;
    const uint16_t *plane_faces;
    const sat_vec3_t *plane_normals;
    uint16_t floor_decal_count;
    const uint16_t *floor_decals;
} stage_support_data_t;
