#pragma once

#include <stdint.h>
#include <saturn/core.h>
#include <saturn/font.h>
#include <saturn/loader.h>
#include <saturn/vdp1.h>

typedef struct {
    sat_loading_screen_t bar;
    sat_ascii_font_t font;
    uint8_t ready;
} loading_screen_t;

static inline void loading_screen_init(loading_screen_t *loading) {
    if (loading->ready) return;
    (void)sat_ascii_font_init_8x8_indexed8(&loading->font, SAT_RGB555(31,31,31),
                                           SAT_RGB555(2,3,6), 6u);
    sat_loading_screen_default(&loading->bar);
    loading->bar.background=SAT_RGB555(2,3,6);
    loading->bar.frame=SAT_RGB555(31,31,31);
    loading->bar.track=SAT_RGB555(4,8,16);
    loading->bar.fill=SAT_RGB555(10,24,26);
    loading->bar.x=34; loading->bar.y=150;
    loading->bar.width=252u; loading->bar.height=9u;
    loading->ready=1u;
}

static inline void loading_screen_draw(loading_screen_t *loading,
                                       const char *title,const char *stage,
                                       uint16_t percent) {
    if (percent>100u) percent=100u;
    const int center=160;
    (void)sat_draw_rect_screen(0,0,320u,224u,loading->bar.background);
    (void)sat_ascii_font_draw_text_screen_centered_indexed8(
        &loading->font,title,center,96,8,0u,0u);
    (void)sat_ascii_font_draw_text_screen_centered_indexed8(
        &loading->font,stage,center,116,8,0u,0u);
    (void)sat_loading_screen_draw_bar(&loading->bar,percent);
}
