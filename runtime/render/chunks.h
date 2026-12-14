#pragma once

#include <stdint.h>
#include <saturn/scene.h>

/* Test an XZ-bounded terrain chunk against a camera-centered radius in world
 * units. A zero radius disables distance culling. */
int render_chunk_outside_radius(const sat_aabb3_t *bounds,
                                const sat_vec3_t *eye,
                                int32_t radius);
