#pragma once

#include <stdint.h>
#include <string.h>
#include <saturn/core.h>
#include <saturn/font.h>
#include <saturn/loader.h>
#include <saturn/vdp1.h>

/* Custom "NOW LOADING" screen: navy gradient backdrop, shadowed title,
 * gold segmented progress bar with percent caption. Drawn by the caller
 * between sat_begin_frame()/sat_end_frame() at each progress step. */
typedef struct {
    sat_ascii_font_t font;       /* white */
    sat_ascii_font_t font_dark;  /* drop shadow */
    sat_ascii_font_t font_gold;  /* stage name / percent */
    sat_loading_screen_t bar;    /* segmented gold bar (LibSaturn) */
    uint8_t ready;
} loading_screen_t;

/* Player-facing stage names for disc program files (EXT.BIN is the castle
 * grounds overlay). Unknown files get a generic label, never the filename. */
static inline const char *loading_stage_label(const char *bin) {
    if (!bin) return "SUPER MARIO 64 DS";
    if (strcmp(bin, "EXT.BIN") == 0) return "CASTLE GROUNDS";
    if (strcmp(bin, "C1F.BIN") == 0) return "CASTLE 1F";
    if (strcmp(bin, "GARDEN.BIN") == 0) return "CASTLE COURTYARD";
    if (strcmp(bin, "CASTLEB1.BIN") == 0) return "CASTLE BASEMENT";
    if (strcmp(bin, "BOB.BIN") == 0 || strcmp(bin, "BOSS.BIN") == 0)
        return "BOB-OMB BATTLEFIELD";
    if (strcmp(bin, "WF.BIN") == 0) return "WHOMP'S FORTRESS";
    if (strcmp(bin, "JRB.BIN") == 0) return "JOLLY ROGER BAY";
    if (strcmp(bin, "CCM.BIN") == 0) return "COOL, COOL MOUNTAIN";
    return "SUPER MARIO 64 DS";
}

static inline void loading_screen_init(loading_screen_t *loading) {
    if (loading->ready) return;
    (void)sat_ascii_font_init_8x8_indexed8(&loading->font, SAT_RGB555(31, 31, 31),
                                           SAT_RGB555(2, 3, 6), 6u);
    (void)sat_ascii_font_init_8x8_indexed8(&loading->font_dark, SAT_RGB555(1, 1, 4),
                                           SAT_RGB555(2, 3, 6), 6u);
    (void)sat_ascii_font_init_8x8_indexed8(&loading->font_gold, SAT_RGB555(31, 23, 7),
                                           SAT_RGB555(2, 3, 6), 6u);
    sat_loading_screen_default(&loading->bar);
    loading->bar.background = SAT_RGB555(2, 3, 6);
    loading->bar.frame = SAT_RGB555(31, 31, 31);
    loading->bar.track = SAT_RGB555(3, 5, 12);
    loading->bar.fill = SAT_RGB555(30, 22, 5);
    loading->bar.fill_alt = SAT_RGB555(23, 16, 3);
    loading->bar.x = 40;
    loading->bar.y = 140;
    loading->bar.width = 240u;
    loading->bar.height = 16u;
    loading->bar.segments = 20u;
    loading->ready = 1u;
}

static inline void loading_screen_draw(loading_screen_t *loading,
                                       const char *title, const char *stage,
                                       uint16_t percent) {
    if (percent > 100u) percent = 100u;
    const int center = 160;
    /* Navy gradient backdrop (8 horizontal bands). */
    for (int band = 0; band < 8; ++band) {
        const uint16_t r = (uint16_t)(6 - band / 2);
        const uint16_t g = (uint16_t)(10 - band);
        (void)sat_draw_rect_screen(0, band * 28, 320u, 28u,
                                   SAT_RGB555(r, g, 26u - (uint16_t)band));
    }
    /* Title with drop shadow, stage name in gold. */
    (void)sat_ascii_font_draw_text_screen_centered_indexed8(
        &loading->font_dark, title, center + 1, 73, 8, 0u, 0u);
    (void)sat_ascii_font_draw_text_screen_centered_indexed8(
        &loading->font, title, center, 72, 8, 0u, 0u);
    (void)sat_ascii_font_draw_text_screen_centered_indexed8(
        &loading->font_gold, stage, center, 92, 8, 0u, 0u);
    /* Segmented gold bar via the library (20 alternating-shade pips). */
    const int bar_y = 140, bar_h = 16;
    (void)sat_loading_screen_draw_bar(&loading->bar, percent);
    /* Percent caption. */
    char pct[8];
    int n = 0;
    if (percent >= 100u) {
        pct[n++] = '1';
        pct[n++] = '0';
        pct[n++] = '0';
    } else {
        if (percent >= 10u)
            pct[n++] = (char)('0' + percent / 10u);
        pct[n++] = (char)('0' + percent % 10u);
    }
    pct[n++] = '%';
    pct[n] = '\0';
    (void)sat_ascii_font_draw_text_screen_centered_indexed8(
        &loading->font_gold, pct, center, bar_y + bar_h + 10, 8, 0u, 0u);
}
