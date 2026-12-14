#include "render/bindings.h"

sat_result_t render_instance_bind(
    sat_scene3d_instance_t *instance,
    sat_scene3d_material_program_t *program_entries,
    sat_scene3d_material_programs_t *programs,
    sat_scene3d_instance_binding_t *binding) {
    if (!instance || !instance->mesh || !instance->materials ||
        !instance->face_materials || !program_entries || !programs || !binding ||
        !instance->material_count)
        return SAT_ERR_INVALID_ARG;

    sat_result_t result=sat_scene3d_material_programs_init(
        programs,instance->materials,instance->material_count,
        program_entries,instance->material_count);
    if (result!=SAT_OK) return result;
    result=sat_scene3d_instance_binding_init(binding,instance->mesh,
        instance->materials,instance->material_count,instance->face_materials);
    if (result!=SAT_OK) return result;
    binding->programs=programs;
    instance->validated_binding=binding;
    return SAT_OK;
}
