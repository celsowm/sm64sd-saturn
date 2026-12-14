#include "intro_runtime.h"

void stage_intro_runtime_begin(uint8_t available,uint8_t requested) {
    (void)available;(void)requested;
}

uint8_t stage_intro_runtime_active(void) {
    return 0u;
}

uint32_t stage_intro_runtime_vram_bytes(void) {
    return 0u;
}

void stage_intro_runtime_init(sat_cd_block_t *block,sat_cd_device_t *device,
                              sat_cdfs_volume_t *volume) {
    (void)block;(void)device;(void)volume;
}

uint8_t stage_intro_runtime_advance(const stage_intro_runtime_context_t *context,
                                    uint32_t elapsed,uint8_t skip) {
    (void)context;(void)elapsed;(void)skip;
    return 0u;
}

uint8_t stage_intro_runtime_sample(const stage_intro_runtime_context_t *context) {
    (void)context;
    return 1u;
}

void stage_intro_runtime_submit(sat_scene_t *scene) {
    (void)scene;
}
