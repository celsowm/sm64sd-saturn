#include "stage_chunks.h"

void render_stage_chunks_setup(const stage_chunks_data_t *data,
                               sat_scene_t *scene,
                               sat_camera3d_t *camera,
                               sat_scene3d_instance_t *instances,
                               sat_projected_vertex_t *projected_vertices,
                               sat_scene3d_face_t *face_queue,
                               uint16_t *queue_first,
                               uint16_t *queue_end,
                               uint16_t projected_capacity,
                               uint16_t projected_vertex_count) {
    (void)data;(void)scene;(void)camera;(void)instances;(void)projected_vertices;
    (void)face_queue;(void)queue_first;(void)queue_end;
    (void)projected_capacity;(void)projected_vertex_count;
}

void render_stage_chunks_init(void) {}
void render_stage_chunks_stop(void) {}
void render_stage_chunks_restart(void) {}
uint8_t render_stage_chunks_submit(const render_stage_chunks_submit_t *submit) {
    (void)submit;
    return 0u;
}
