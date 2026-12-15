#pragma once
#include <stdint.h>

/* Extracted DS message texts for the buddy/boss talks (Mario lines from
 * msg_data_nes.bin, decoded with the decomp's BMG tool). Lines are
 * re-wrapped to 36 columns for the 8x8 HUD font; DS button-icon commands
 * in the cannon message are spelled out (D-Pad / A). Character variants
 * for Luigi/Wario/Yoshi are omitted: the port is Mario-only. */
#define SM64DS_DIALOGUE_LINES_PER_PAGE 5u

const char* sm64ds_dialogue_text(uint16_t msg);
uint8_t sm64ds_dialogue_lines(uint16_t msg);
uint8_t sm64ds_dialogue_pages(uint16_t msg);
/* Pointer to the start of 0-based line `line`, or NULL if out of range.
 * The line runs to the next '\n' or the terminating NUL. */
const char* sm64ds_dialogue_line(uint16_t msg, uint8_t line);
