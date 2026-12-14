#pragma once

#include "../diagnostics.h"
#include "../painter.h"
#include "stage_data.h"
#include "mario_preview.h"
#include "mario_head.h"
#include <limits.h>
#include <saturn/math2d.h>
#include <saturn/math3d.h>

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_DIAG_FAR_DEPTH_COUNT
#define SM64DS_DIAG_FAR_DEPTH_COUNT 0
#endif

extern const render_diag_context_t *render_diag_context;
#define diag render_diag_context
#define ONE SAT_FX16_ONE
#define CAP 2048u
#define N MARIO_PREVIEW_VERTEX_COUNT
#define F MARIO_PREVIEW_FACE_COUNT
#define HN MARIO_HEAD_VERTEX_COUNT
#define HF MARIO_HEAD_FACE_COUNT
#define CF CASTLE_FACE_COUNT
#define scene (*diag->scene)
#define camera (*diag->view)
#define castle (*diag->castle)
#define cv (diag->castle_vertices)
#define ci (diag->castle_indices)
#define cp (diag->castle_projected)
#define body_proj (diag->body_projected)
#define indices (diag->body_indices)
#define world_vertices (diag->body_vertices)
#define hp (diag->head_projected)
#define hi (diag->head_indices)
#define hw (diag->head_vertices)
#define castle_face_source (diag->face_source)
#define castle_flat_faces (diag->flat_faces)
#define castle_support_faces (diag->support_faces)
#define castle_support_normals (diag->support_normals)
