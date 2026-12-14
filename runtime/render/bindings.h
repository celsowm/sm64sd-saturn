#pragma once

#include <saturn/scene.h>

/* Prepare the validated, immutable material binding used when submitting an
 * instance. The instance's mesh, material table and face map remain caller-owned. */
sat_result_t render_instance_bind(
    sat_scene3d_instance_t *instance,
    sat_scene3d_material_program_t *program_entries,
    sat_scene3d_material_programs_t *programs,
    sat_scene3d_instance_binding_t *binding);
