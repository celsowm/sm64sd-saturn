#include "render/diagnostics.h"

#include <saturn/color.h>

#include "mario_preview.h"
#include "stage_data.h"

#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_DIAG_CASTLE_FALLBACK_COLOR
#define SM64DS_DIAG_CASTLE_FALLBACK_COLOR 0
#endif
#ifndef SM64DS_DIAG_NO_CULL
#define SM64DS_DIAG_NO_CULL 0
#endif
#ifndef SM64DS_DIAG_SOLID
#define SM64DS_DIAG_SOLID 0
#endif
#ifndef SM64DS_DIAG_FACE_IDS
#define SM64DS_DIAG_FACE_IDS 0
#endif
#ifndef SM64DS_DIAG_CASTLE_FACE_IDS
#define SM64DS_DIAG_CASTLE_FACE_IDS 0
#endif

#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_FACE_IDS
static sat_scene3d_material_t body_face_ids[MARIO_PREVIEW_FACE_COUNT]
    __attribute__((section(".wram_l"),aligned(4)));
#endif
#if SM64DS_VISUAL_DIAGNOSTICS && SM64DS_DIAG_CASTLE_FACE_IDS
static sat_scene3d_material_t castle_face_ids[CASTLE_FACE_COUNT]
    __attribute__((section(".wram_l"),aligned(4)));
#endif

void render_diag_prepare_scene(const render_diag_scene_context_t *context) {
#if SM64DS_VISUAL_DIAGNOSTICS
    if (!context) return;

    if (SM64DS_DIAG_CASTLE_FALLBACK_COLOR)
        for (uint16_t i=0;i<context->castle_material_count;++i)
            if (context->castle_materials[i].rgb555)
                context->castle_materials[i].rgb555=SAT_RGB555(31,0,31);

    if (SM64DS_DIAG_NO_CULL) {
        context->castle->cull_backfaces=0;
        context->actor->cull_backfaces=0;
        context->head->cull_backfaces=0;
        for (uint8_t i=0;i<context->castle_segment_count;++i)
            context->castle_segments[i].cull_backfaces=0;
    }
    if (SM64DS_DIAG_SOLID) {
        sat_scene3d_material_t *sets[]={context->body_materials,
            context->castle_materials,context->head_materials};
        const uint16_t counts[]={context->body_material_count,
            context->castle_material_count,context->head_material_count};
        for (unsigned set=0;set<3;++set) for (uint16_t i=0;i<counts[set];++i) {
            uint16_t r=(uint16_t)((i*13u+7u)&31u);
            uint16_t g=(uint16_t)((i*19u+11u)&31u);
            uint16_t b=(uint16_t)((i*23u+17u)&31u);
            sets[set][i].kind=SAT_SCENE3D_RGB;
            sets[set][i].rgb555=(uint16_t)(0x8000u|r|(g<<5)|(b<<10));
        }
    }
#if SM64DS_DIAG_FACE_IDS
    for (uint16_t i=0;i<MARIO_PREVIEW_FACE_COUNT;++i) {
        body_face_ids[i]=(sat_scene3d_material_t){0};
        body_face_ids[i].kind=SAT_SCENE3D_RGB;
        body_face_ids[i].rgb555=(uint16_t)(0x8000u|(((i+1u)*109u)&0x7fffu));
        body_face_ids[i].color_calc_slot=SAT_INDEXED_SOLID_OPAQUE;
        context->body_face_materials[i]=i;
    }
    context->actor->materials=body_face_ids;
    context->actor->material_count=MARIO_PREVIEW_FACE_COUNT;
#endif
#if SM64DS_DIAG_CASTLE_FACE_IDS
    for (uint16_t i=0;i<CASTLE_FACE_COUNT;++i) {
        castle_face_ids[i]=(sat_scene3d_material_t){0};
        castle_face_ids[i].kind=SAT_SCENE3D_RGB;
        castle_face_ids[i].rgb555=(uint16_t)(0x8000u|(((i+1u)*109u)&0x7fffu));
        castle_face_ids[i].color_calc_slot=SAT_INDEXED_SOLID_OPAQUE;
        context->castle_face_materials[i]=i;
    }
    context->castle->materials=castle_face_ids;
    context->castle->material_count=CASTLE_FACE_COUNT;
    for (uint8_t i=0;i<context->castle_segment_count;++i) {
        context->castle_segments[i].materials=castle_face_ids;
        context->castle_segments[i].material_count=CASTLE_FACE_COUNT;
    }
#endif
#else
    (void)context;
#endif
}
