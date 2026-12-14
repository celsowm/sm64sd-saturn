#pragma once

#include <saturn/skin3d.h>
#include "pose.h"

/* Sample one animated skeleton and update its skinned mesh and bounds. All
 * scratch storage belongs to the caller so stage memory placement stays
 * explicit. */
sat_result_t render_skin_update(const sat_skeleton_asset_t *skeleton,
                                const sat_skin_asset_t *skin,
                                const sat_skeleton_clip_t *clip,
                                const sm64ds_scale_clip_t *scale_clip,
                                sat_fx16_t time,
                                sat_skeleton_pose_joint_t *pose,
                                sat_vec3_t *scales,
                                sat_mat4_t *world,
                                uint16_t joint_count,
                                sat_mesh_t *mesh,
                                sat_aabb3_t *bounds);
