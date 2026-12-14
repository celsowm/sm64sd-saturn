#ifndef SM64DS_STAGE_FRAME_METRICS_H
#define SM64DS_STAGE_FRAME_METRICS_H

#include <stdint.h>

#define STAGE_FRAME_METRICS_WINDOW 8u

typedef struct {
    uint32_t frame_ms[STAGE_FRAME_METRICS_WINDOW];
    uint32_t cpu_ms[STAGE_FRAME_METRICS_WINDOW];
    uint32_t frame_sum, cpu_sum, previous_late_swaps;
    uint8_t index, count;
} stage_frame_metrics_t;

typedef struct {
    uint32_t average_frame_ms;
    uint32_t average_cpu_ms;
    uint32_t frames_per_second;
    uint32_t late_swap_delta;
} stage_frame_metrics_sample_t;

stage_frame_metrics_sample_t stage_frame_metrics_update(
    stage_frame_metrics_t *metrics, uint32_t elapsed_ms, uint32_t cpu_ms,
    uint32_t total_late_swaps);

#endif
