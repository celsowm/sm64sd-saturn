#include "skinning.h"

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
                                sat_aabb3_t *bounds) {
    if (!skeleton || !skin || !clip || !scale_clip || !pose || !scales ||
        !world || !mesh || !bounds || joint_count==0u)
        return SAT_ERR_INVALID_ARG;
    sat_result_t result=sat_clip_sample(clip,time,pose,joint_count);
    if (result!=SAT_OK) return result;
    result=sm64ds_clip_sample_scale(scale_clip,clip,time,scales,joint_count);
    if (result!=SAT_OK) return result;
    result=sm64ds_pose_world_matrices(skeleton,pose,scales,world,joint_count);
    if (result!=SAT_OK) return result;
    return sat_skin_update_mesh(skin,world,joint_count,mesh,0,bounds);
}
