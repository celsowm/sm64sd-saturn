#pragma once

#include <stdint.h>

typedef struct {
    int32_t surface_y;
    int32_t min_x, max_x, min_z, max_z;
    uint8_t plane_available;
} stage_water_data_t;
