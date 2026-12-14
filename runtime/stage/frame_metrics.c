#include "frame_metrics.h"

stage_frame_metrics_sample_t stage_frame_metrics_update(
    stage_frame_metrics_t *metrics, uint32_t elapsed_ms, uint32_t cpu_ms,
    uint32_t total_late_swaps) {
    if (!metrics) return (stage_frame_metrics_sample_t){0};
    if (cpu_ms > 250u) cpu_ms = 250u;

    const uint8_t index = metrics->index;
    metrics->frame_sum -= metrics->frame_ms[index];
    metrics->cpu_sum -= metrics->cpu_ms[index];
    metrics->frame_ms[index] = elapsed_ms;
    metrics->cpu_ms[index] = cpu_ms;
    metrics->frame_sum += elapsed_ms;
    metrics->cpu_sum += cpu_ms;
    metrics->index = (uint8_t)((index + 1u) % STAGE_FRAME_METRICS_WINDOW);
    if (metrics->count < STAGE_FRAME_METRICS_WINDOW) ++metrics->count;

    const uint32_t divisor = metrics->count;
    const uint32_t average_frame_ms = divisor
        ? (metrics->frame_sum + divisor / 2u) / divisor : elapsed_ms;
    const uint32_t average_cpu_ms = divisor
        ? (metrics->cpu_sum + divisor / 2u) / divisor : cpu_ms;
    const uint32_t fps = metrics->frame_sum
        ? (divisor * 1000u + metrics->frame_sum / 2u) / metrics->frame_sum : 0u;
    const uint32_t late_delta = total_late_swaps - metrics->previous_late_swaps;
    metrics->previous_late_swaps = total_late_swaps;
    return (stage_frame_metrics_sample_t){average_frame_ms,average_cpu_ms,fps,late_delta};
}
