#pragma once

#include <stdint.h>
#include <saturn/math3d.h>
#include <saturn/scene.h>

typedef struct {
    uint8_t current;
    uint32_t visible_mask;
    uint8_t visible_count;
} stage_rooms_state_t;

typedef struct {
    uint8_t count;
    const uint16_t *face_first;
    const uint16_t *face_count;
    const uint16_t *vertex_first;
    const uint16_t *vertex_count;
    const sat_aabb3_t *bounds;
    const uint8_t *support_segments;
    const sat_vec3_t *minimum;
    const sat_vec3_t *maximum;
    const uint32_t *adjacent;
    uint8_t portal_count;
    const sat_vec3_t *portal_position;
    const uint8_t *portal_room_a;
    const uint8_t *portal_room_b;
} stage_rooms_data_t;

void stage_rooms_reset(stage_rooms_state_t *state);
void stage_rooms_update(stage_rooms_state_t *state,
                        const stage_rooms_data_t *rooms,
                        const sat_vec3_t *player_feet,
                        uint8_t player_grounded,
                        const sat_vec3_t *camera_eye,
                        const sat_vec3_t *camera_target);
