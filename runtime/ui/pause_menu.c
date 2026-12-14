#include "pause_menu.h"

pause_menu_action_t pause_menu_update(int *paused, uint8_t *selection,
                                      const sat_pad_state_t *pad,
                                      uint8_t exit_available) {
    if (!paused || !selection || !pad) return PAUSE_MENU_NO_ACTION;
    if (!*paused) {
        if (!(pad->pressed&SAT_PAD_START)) return PAUSE_MENU_NO_ACTION;
        *paused=1;
        *selection=0u;
        return PAUSE_MENU_NO_ACTION;
    }

    if ((pad->pressed&(SAT_PAD_START|SAT_PAD_B))!=0u) {
        *paused=0;
        *selection=0u;
        return PAUSE_MENU_RESUMED;
    }
    if (exit_available && (pad->pressed&(SAT_PAD_UP|SAT_PAD_DOWN))!=0u)
        *selection=(uint8_t)(*selection?0u:1u);
    else if (!exit_available)
        *selection=0u;

    if (!(pad->pressed&SAT_PAD_A)) return PAUSE_MENU_NO_ACTION;
    if (*selection==0u) {
        *paused=0;
        return PAUSE_MENU_RESUMED;
    }
    if (exit_available) return PAUSE_MENU_EXIT_COURSE;
    return PAUSE_MENU_NO_ACTION;
}
