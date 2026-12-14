#pragma once

#include <stdint.h>
#include <saturn/input.h>

typedef enum {
    PAUSE_MENU_NO_ACTION=0,
    PAUSE_MENU_RESUMED,
    PAUSE_MENU_EXIT_COURSE
} pause_menu_action_t;

pause_menu_action_t pause_menu_update(int *paused, uint8_t *selection,
                                      const sat_pad_state_t *pad,
                                      uint8_t exit_available);
