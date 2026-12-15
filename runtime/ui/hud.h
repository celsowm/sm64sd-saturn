#pragma once
#include <stdint.h>
#include <saturn/font.h>
#include <saturn/scene.h>
#include "../player/player.h"
#include "../camera/controller.h"

#define SM64DS_HUD_FONT_BYTES (SAT_ASCII_FONT_GLYPH_COUNT * SAT_ASCII_FONT_GLYPH_WIDTH * SAT_ASCII_FONT_GLYPH_HEIGHT)

typedef struct {
    const sm64ds_player_t *player;
    const camera_controller_t *camera_state;
    const sat_camera3d_t *view;
    const sat_scene_stats_t *stats;
    int32_t facing, camera_clearance, floor_height;
    uint32_t fps, avg_ms, avg_cpu_ms, late_delta, texture_remaining;
    uint16_t clip, support_pushed, trees_drawn, signs_drawn;
    uint16_t chunks_drawn, rooms_drawn, current_room;
    uint16_t paintings_drawn, doors_drawn, toads_drawn;
    uint8_t mode, paused, floor_ok, camera_high, stars;
    uint16_t talk_msg;         /* DS dialogue id for this frame, 0 = none */
    uint8_t talk_page;
    uint8_t show_props, show_chunks, show_rooms;
    int16_t floor_ny_pct;
} sm64ds_hud_frame_t;

void sm64ds_hud_init(void);
uint8_t sm64ds_hud_mode(void);
void sm64ds_hud_set_mode(uint8_t mode);
void sm64ds_hud_cycle_mode(void);
void sm64ds_hud_draw_text(int x, int y, const char *text);
void sm64ds_hud_draw_pause_menu(uint8_t selection, uint8_t exit_available);
void sm64ds_hud_draw(const sm64ds_hud_frame_t *frame);
