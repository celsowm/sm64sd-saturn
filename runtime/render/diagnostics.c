#include "diagnostics.h"

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_DIAG_SUPPORT_DEPTH
#define SM64DS_DIAG_SUPPORT_DEPTH 0
#endif
#ifndef SM64DS_DIAG_PAIR_DEPTH
#define SM64DS_DIAG_PAIR_DEPTH 0
#endif
#ifndef SM64DS_DIAG_GEOMETRIC_DEPTH
#define SM64DS_DIAG_GEOMETRIC_DEPTH 0
#endif
#ifndef SM64DS_DIAG_FAR_DEPTH_COUNT
#define SM64DS_DIAG_FAR_DEPTH_COUNT 0
#endif

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0
#if SM64DS_DIAG_SUPPORT_DEPTH
void render_diag_support_algorithm(uint16_t,uint16_t,uint16_t,uint16_t);
#endif
#if SM64DS_DIAG_PAIR_DEPTH
void render_diag_pair_algorithm(uint16_t,uint16_t,uint16_t,uint16_t,uint16_t);
#endif
#if SM64DS_DIAG_GEOMETRIC_DEPTH
void render_diag_geometric_algorithm(uint16_t,uint16_t);
#endif
#if !SM64DS_DIAG_SUPPORT_DEPTH && !SM64DS_DIAG_PAIR_DEPTH && !SM64DS_DIAG_GEOMETRIC_DEPTH
void render_diag_far_algorithm(uint16_t,uint16_t);
#endif
#endif
volatile render_support_diag_stats_t g_sm64ds_support_diag;
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0
const render_diag_context_t *render_diag_context;
#endif

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FAR_DEPTH_COUNT > 0
void render_diag_bind(const render_diag_context_t *context) {
    render_diag_context=context;
}
#if SM64DS_DIAG_SUPPORT_DEPTH
void render_diag_support(uint16_t first,uint16_t end,uint16_t actor_first,uint16_t actor_end) {
    render_diag_support_algorithm(first,end,actor_first,actor_end);
}
#else
void render_diag_support(uint16_t a,uint16_t b,uint16_t c,uint16_t d) {(void)a;(void)b;(void)c;(void)d;}
#endif
#if SM64DS_DIAG_PAIR_DEPTH
void render_diag_pair(uint16_t ground_first,uint16_t ground_end,uint16_t actor_first,
                      uint16_t actor_end,uint16_t actor_head_end) {
    render_diag_pair_algorithm(ground_first,ground_end,actor_first,actor_end,actor_head_end);
}
#else
void render_diag_pair(uint16_t a,uint16_t b,uint16_t c,uint16_t d,uint16_t e) {
    (void)a;(void)b;(void)c;(void)d;(void)e;
}
#endif
#if SM64DS_DIAG_GEOMETRIC_DEPTH
void render_diag_geometric(uint16_t first,uint16_t end) {
    render_diag_geometric_algorithm(first,end);
}
#else
void render_diag_geometric(uint16_t a,uint16_t b) {(void)a;(void)b;}
#endif
#if !SM64DS_DIAG_SUPPORT_DEPTH && !SM64DS_DIAG_PAIR_DEPTH && !SM64DS_DIAG_GEOMETRIC_DEPTH
void render_diag_far(uint16_t first,uint16_t end) {render_diag_far_algorithm(first,end);}
#else
void render_diag_far(uint16_t first,uint16_t end) {(void)first;(void)end;}
#endif
#else
void render_diag_bind(const render_diag_context_t *context) {(void)context;}
void render_diag_far(uint16_t a,uint16_t b) {(void)a;(void)b;}
void render_diag_support(uint16_t a,uint16_t b,uint16_t c,uint16_t d) {(void)a;(void)b;(void)c;(void)d;}
void render_diag_pair(uint16_t a,uint16_t b,uint16_t c,uint16_t d,uint16_t e) {
    (void)a;(void)b;(void)c;(void)d;(void)e;
}
void render_diag_geometric(uint16_t a,uint16_t b) {(void)a;(void)b;}
#endif
