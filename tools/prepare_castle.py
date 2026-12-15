#!/usr/bin/env python3
"""Prepare a private, full-detail castle walking scene from a local ROM."""
import argparse
from collections import Counter
import json
import math
import struct
from pathlib import Path
from sm64ds_pipeline.filesystem import Filesystem
from sm64ds_pipeline.bca import Animation
from sm64ds_pipeline.bmd import convert_bmd
from sm64ds_pipeline.cli import main as convert
from sm64ds_pipeline.emit import emit_model
from sm64ds_pipeline.kcl import Prism, decode_kcl
from sm64ds_pipeline.actor_model import bake_actor
from sm64ds_pipeline.level import actor_placements, level_paths, level_props, read_level, stage_overlay, view_types
from actor_registry import ACTORS
from stage_table import BY_NAME, STAGES, castle_1f_entrance
from sm64ds_pipeline.sdat import SdatArchive, resample_wave_s8
from sm64ds_pipeline.skybox import emit_skybox
from sm64ds_pipeline.sky_panorama import emit_sky_panorama
from sm64ds_pipeline.textures import SourceTexture, bake_face, index_bakes, index_bakes_lut4, BakedTexture
from sm64ds_pipeline.subdivide import (cut_faces_against_boxes, cut_faces_at_height, split_large_faces,
                                       split_long_edges)
from sm64ds_pipeline.sdk_split import split_nearby
from sm64ds_pipeline.quad_merge import merge_coplanar_quads
from sm64ds_pipeline.adaptive_bake import adaptive_bakes, adaptive_lut4_bakes
from sm64ds_pipeline.support_planes import support_planes
from sm64ds_pipeline.level_objects import (
    CASTLE_1F_OVERLAY_ID,
    DS_TO_SATURN_SCALE,
    CASTLE_GROUNDS_OVERLAY_ID,
    DoorPlacement,
    castle_1f_wave_table,
    extract_castle_1f_objects,
    extract_clps_masks,
    extract_clps_camera,
)


def fx(value):
    result = round(value * 65536)
    if not -2**31 <= result < 2**31:
        raise ValueError('fixed-point overflow')
    return result


def _ironball_path_data(fs, stage, placements):
    """Level paths trimmed to those IRONBALL placements actually use.

    Spawner placements (param low nibble 0) spawn balls whose path id is
    param bits 8-11; direct kind 2/4 placements carry their path id in
    the same nibble. Unused defs stay as zero-count slots so runtime
    path lookup by id is unchanged.
    """
    full = level_paths(fs, stage)
    if not full:
        return None
    defs, nodes = full
    needed = set()
    for p in placements:
        param = p[4] if len(p) > 4 else 0
        kind = param & 0xF
        if kind == 0 or kind in (2, 4):
            needed.add((param >> 8) & 0xF)
    if not needed:
        return None
    out_defs = []
    out_nodes = []
    for pid, (first, count) in enumerate(defs):
        if pid in needed and count:
            out_defs.append((len(out_nodes), count))
            out_nodes.extend(nodes[first:first + count])
        else:
            out_defs.append((0, 0))
    return out_defs, out_nodes


def _filter_actor_params(kind, placements):
    param_filter = ACTORS[kind].param_filter
    if param_filter is None:
        return placements
    mask, expected = param_filter
    return [placement for placement in placements
            if (placement[4] & mask) == expected]


def vec(value):
    return '{' + ','.join(str(fx(v)) for v in value) + '}'


RIPPLE_GRID = 8  # 8x8 tile grid per rippling painting (VDP1 sub-textures)
SUPPORTED_STAGES = tuple(s.name for s in STAGES if s.profile != 'skip')


def _ds412_to_fx16(value: int) -> int:
    """DS 4.12 length -> Saturn 16.16: /4096 * 0.064 * 65536 = *1.024."""
    return int(round(value * 1.024))


def _ripple_wave_row(param: int) -> int:
    """Front WaveParams row for a picture-gate param's width nibble."""
    size = (param & 0xF) + 1
    try:
        return {3: 0, 4: 1, 5: 2, 6: 3, 7: 4, 8: 5, 16: 5}[size]
    except KeyError as exc:
        raise ValueError(f'no picture-gate wave row for width step {size}') from exc



def aabb_literal(lo, hi):
    """Emit a sat_aabb3_t covering [fx(lo), fx(hi)] with >=0 half-extents."""
    fl = [fx(v) for v in lo]
    fh = [fx(v) for v in hi]
    center = [(a + b) // 2 for a, b in zip(fl, fh)]
    half = [max(0, (b - a + 1) // 2 + 1) for a, b in zip(fl, fh)]
    return '{{' + ','.join(map(str, center)) + '},{' + ','.join(map(str, half)) + '}}'


def array(values, size=16):
    return '\n'.join(','.join(str(v) for v in values[i:i + size]) + ',' for i in range(0, len(values), size))


def hex_array(values, size=12):
    return '\n'.join(','.join(f'0x{v:04x}' for v in values[i:i + size]) + ',' for i in range(0, len(values), size))


def _build_castle_props(fs: Filesystem, stage: str):
    """Build the outdoor stage's billboard tree asset; signs use actor kinds."""
    trees, signs = level_props(fs, stage)

    # Billboard tree: derive exact world quad extents from bomb_tree.bmd at 0.5x actor scale
    # and crop transparent horizontal/vertical margins to an 8-aligned VDP1 LUT4 sprite.
    tree_bmd = convert_bmd(fs.read('data/normal_obj/tree/bomb_tree.bmd'))
    tt = tree_bmd.material_textures[0]
    if tt is None:
        raise ValueError('bomb_tree.bmd is missing its texture')
    opaque_xs = [x for y in range(tt.height) for x in range(tt.width) if tt.pixels[y * tt.width + x][3] >= 128]
    opaque_ys = [y for y in range(tt.height) for x in range(tt.width) if tt.pixels[y * tt.width + x][3] >= 128]
    u0 = (min(opaque_xs) // 8) * 8
    u1 = min(tt.width, ((max(opaque_xs) + 8) // 8) * 8)
    w_crop = u1 - u0
    if w_crop % 8 != 0:
        u0 = max(0, u1 - ((w_crop // 8) * 8))
        w_crop = u1 - u0
    v0 = min(opaque_ys)
    v1 = max(opaque_ys) + 1
    h_crop = v1 - v0

    # Derive texel-to-world scale directly from face 0 of bomb_tree.bmd (actor scale = 0.5).
    tverts = [tuple(c * (1 << tree_bmd.scale_shift) * 0.5 / 4096.0 for c in (v.x, v.y, v.z))
              for v in tree_bmd.vertices]
    f0 = tree_bmd.faces[0]
    uv0 = tree_bmd.face_uvs[0]
    p_base, p_apex, p_right = tverts[f0[0]], tverts[f0[1]], tverts[f0[2]]
    dx_du = (p_right[0] - p_base[0]) / (uv0[2][0] - uv0[0][0])
    dy_dv = (p_apex[1] - p_base[1]) / (uv0[0][1] - uv0[1][1])
    u_center = uv0[0][0]
    v_bottom = uv0[0][1]
    tree_left = (u0 - u_center) * dx_du
    tree_right = (u1 - u_center) * dx_du
    tree_bottom = (v_bottom - v1) * dy_dv
    tree_top = (v_bottom - v0) * dy_dv

    crop_px = tuple(tt.pixels[y * tt.width + x] for y in range(v0, v1) for x in range(u0, u1))
    tree_texs, tree_luts, tree_lut_cnt, _ = index_bakes_lut4([BakedTexture(w_crop, h_crop, crop_px)], groups=[0])
    tree_bytes = tree_lut_cnt * 32 + len(tree_texs[0].pixels)

    h_lines = [
        f'#define CASTLE_TREE_COUNT {len(trees)}u',
        'extern stage_props_asset_t castle_props;',
    ]

    t0 = tree_texs[0]
    c_lines = [
        'static const sat_vec3_t tree_vertices[4]={',
        f'{vec((tree_left, tree_top, 0.0))},{vec((tree_right, tree_top, 0.0))},',
        f'{vec((tree_right, tree_bottom, 0.0))},{vec((tree_left, tree_bottom, 0.0))}',
        '};',
        'static const uint16_t tree_faces[4]={0,1,2,3};',
        'static const uint16_t tree_face_textures[1]={0};',
        'static const uint8_t tree_pixels_0[]={', array(t0.pixels), '};',
        'static const sat_model_texture_asset_t tree_textures[1]={',
        f'{{.pixels=tree_pixels_0,.width={t0.width},.height={t0.height},'
        f'.palette_slot={t0.lut_slot},.flags=SAT_MODEL_TEXTURE_LUT4,.pixel_count={t0.width * t0.height}}},',
        '};',
        'static const uint16_t tree_luts[]={', hex_array(tree_luts), '};',
        'static const sat_model_asset_t tree_model={.vertices=tree_vertices,.vertex_count=4,'
        '.indices=tree_faces,.face_count=1,.face_texture_indices=tree_face_textures,'
        '.textures=tree_textures,.texture_count=1,.palettes_rgb555=0,.palette_count=0,'
        f'.palette_base=0,.luts_rgb555=tree_luts,.lut_count={tree_lut_cnt}}};',
        f'static const sat_vec3_t tree_positions[{max(1, len(trees))}]={{',
        ',\n'.join(vec(t.position) for t in trees) if trees else '{0,0,0}',
        '};',
        f'static const uint8_t tree_areas[{max(1, len(trees))}]={{',
        array([t.area for t in trees] or [255]),
        '};',
        'stage_props_asset_t castle_props={',
        '.model=&tree_model,.tree_positions=tree_positions,.tree_areas=tree_areas,',
        f'.tree_left={fx(tree_left)},.tree_right={fx(tree_right)},',
        f'.tree_bottom={fx(tree_bottom)},.tree_top={fx(tree_top)},',
        '.tree_count=CASTLE_TREE_COUNT',
        '};',
    ]
    return h_lines, c_lines, {
        'castle_tree_count': len(trees),
        'castle_sign_count': len(signs),
        'castle_tree_texture_bytes': tree_bytes,
    }


def _painting_box(p, fx):
    """Axis-aligned trigger box in front of a wall painting (Saturn units)."""
    x, y, z = p.position
    half, depth = p.width / 2 + 4.0, 16.0
    if p.yaw_deg in (90, 270):
        xs, zs = (x - depth, x + depth), (z - half, z + half)
    else:
        xs, zs = (x - half, x + half), (z - depth, z + depth)
    return (fx(xs[0]), fx(y - 30.0), fx(zs[0]), fx(xs[1]), fx(y + p.height + 8.0), fx(zs[1]))


def _door_warp_box(doors, door_type, fx):
    """Axis-aligned trigger covering the paired leaves of a stage transition door."""
    points = [d.position for d in doors if d.door_type == door_type]
    if not points:
        return EMPTY_BOX
    return (fx(min(p[0] for p in points) - 20.0),
            fx(min(p[1] for p in points) - 40.0),
            fx(min(p[2] for p in points) - 20.0),
            fx(max(p[0] for p in points) + 20.0),
            fx(max(p[1] for p in points) + 40.0),
            fx(max(p[2] for p in points) + 20.0))


EMPTY_BOX = (1, 1, 1, 0, 0, 0)   # min > max: never triggers (hotkey-only target)


def _stage_warps(stage, stage_entrance, warp_target, c1f_objs, fx, spawn_yaw=None,
                 castle_spawn=None, stage_doors=()):
    """(entrances, warps): spawn points by id and trigger boxes to other stages.

    Entrance ids: 0 default, 1 return from the other castle stage, 2 intro
    (castle only), 3 and up: returns from courses. A warp is
    (box, target binary, entrance id in the target, needs-air flag).
    """
    if stage == 'castle_1f':
        spawn = (fx(-64.0), fx(64.0), fx(24.0), 0, 180)
        if stage_entrance is not None:  # --spawn test override (x, z, floor Y, yaw)
            ex, ey, ez, eyaw = stage_entrance
            spawn = (fx(ex), fx(ez), fx(ey + 512.0), eyaw, (eyaw + 180) % 360)
        entrances = [spawn, spawn, spawn]
        warps = [((fx(-78.0), fx(-4.0), fx(124.0), fx(-50.0), fx(18.0), fx(144.0)),
                  warp_target or '0.BIN', 1, 0)]
        for st in (t for t in STAGES if t.enabled and t.painting and t.name != 'main_garden'):
            pt = next(p for p in c1f_objs.paintings if p.model_path.endswith(f'{st.painting}.bmd'))
            nx, nz = math.sin(math.radians(pt.yaw_deg)), math.cos(math.radians(pt.yaw_deg))  # wall normal
            entrances.append((fx(pt.position[0] + 30.0 * nx), fx(pt.position[2] + 30.0 * nz),
                              fx(pt.position[1] + 64.0), pt.yaw_deg, (pt.yaw_deg + 180) % 360))
            warps.append((_painting_box(pt, fx), f'{st.bin}.BIN', 0, 0))
        warps.append((_door_warp_box(c1f_objs.doors if c1f_objs else (), 6, fx),
                      'CASTLEB1.BIN', 0, 0))
        return entrances, warps
    if stage_entrance is None:  # Castle Grounds
        spawn = (fx(0.0), fx(256.0), fx(512.0), 0, 180)
        if castle_spawn is not None:  # --spawn test override (x, z, floor Y, --spawn-yaw)
            cx, cz, cy = castle_spawn
            cyaw = (spawn_yaw or 0) % 360
            spawn = (fx(cx), fx(cz), fx(cy + 16.0), cyaw, (cyaw + 180) % 360)
        ret = (fx(0.0), fx(-18.0), fx(80.0), 180, 0)
        return [spawn, ret, spawn], [((fx(-16.0), fx(44.0), fx(-74.0), fx(16.0), fx(66.0), fx(-58.0)),
                                      warp_target or 'C1F.BIN', 0, 0)]
    ex, ey, ez, eyaw = stage_entrance
    if spawn_yaw is not None:
        eyaw = spawn_yaw % 360
    # Boss-rush spawn: stand on the summit arena floor just below the boss's
    # authored position, so he is reachable without a climb. The arena floor
    # is the KCL height at the boss's XZ, which the model bounds cannot give.
    # The spawn override (if any) already gives the floor Y; _stage_warps
    # adds +512 for the drop-in height above it.
    spawn = (fx(ex), fx(ez), fx(ey + 512.0), eyaw, (eyaw + 180) % 360)
    # The courtyard has no course painting, so it has no 1F return entrance:
    # its return warp is inert (an empty box never fires).
    if not BY_NAME[stage].painting:
        warps = [(EMPTY_BOX, 'C1F.BIN', 0, 0)]
        if stage == 'castle_b1':
            warps.append((_door_warp_box(stage_doors, 6, fx),
                          'C1F.BIN', 1, 0))
        return [spawn, spawn, spawn], warps
    return [spawn, spawn, spawn], [(EMPTY_BOX, 'C1F.BIN', castle_1f_entrance(stage), 0)]


def _build_castle_1f_props(fs: Filesystem):
    """Build Castle 1F painting and door assets; KINOPIO uses the actor pipeline."""
    objs = extract_castle_1f_objects(fs)
    generic_static_paintings = {
        (p.model_path, p.param, p.room) for p in objs.paintings
        if p.model_path == 'data/picture/for_sm.bmd' and p.state == 2
    }
    paintings = [p for p in objs.paintings
                 if (p.model_path, p.param, p.room) not in generic_static_paintings]

    # 1. Course paintings. Each unique picture gets one crisp 64x64 LUT4 flat
    # texture, plus (for the proximity-ripple state row) an 8x8 grid of 16x16
    # LUT4 tiles sharing that picture's palette. VDP1 cannot sample arbitrary
    # per-vertex UVs, so the wave mesh draws one textured quad per tile.
    unique_paths = []
    path_to_idx = {}
    sources = {}
    for p in paintings:
        if p.model_path not in path_to_idx:
            path_to_idx[p.model_path] = len(unique_paths)
            unique_paths.append(p.model_path)
            pbmd = convert_bmd(fs.read(p.model_path))
            ptex = pbmd.material_textures[0]
            if ptex is None:
                raise ValueError(f'{p.model_path} is missing its texture')
            uv = ((0.0, 0.0), (float(ptex.width), 0.0),
                  (float(ptex.width), float(ptex.height)), (0.0, float(ptex.height)))
            sources[p.model_path] = (ptex, bake_face(ptex, uv, 64, samples=2))

    ripple_paths = {p.model_path for p in paintings if p.state == 0}
    for path in ripple_paths:
        ptex = sources[path][0]
        if ptex.width % RIPPLE_GRID or ptex.height % RIPPLE_GRID:
            raise ValueError(f'{path} texture {ptex.width}x{ptex.height} does not split into {RIPPLE_GRID} tiles')
        tile_w, tile_h = ptex.width // RIPPLE_GRID, ptex.height // RIPPLE_GRID
        if tile_w != tile_h or tile_w % 8:
            raise ValueError(f'{path} ripple tiles are {tile_w}x{tile_h}; VDP1 needs square multiples of 8')

    bakes = []
    groups = []
    flat_face = {}
    tile_face_start = {}
    for path in unique_paths:
        model_idx = path_to_idx[path]
        flat_face[path] = len(bakes)
        bakes.append(sources[path][1])
        groups.append(model_idx)
        if path in ripple_paths:
            ptex = sources[path][0]
            tile_w, tile_h = ptex.width // RIPPLE_GRID, ptex.height // RIPPLE_GRID
            tile_face_start[path] = len(bakes)
            for gy in range(RIPPLE_GRID):
                for gx in range(RIPPLE_GRID):
                    x0, y0 = gx * tile_w, gy * tile_h
                    x1, y1 = x0 + tile_w, y0 + tile_h
                    uv = ((float(x0), float(y0)), (float(x1), float(y0)),
                          (float(x1), float(y1)), (float(x0), float(y1)))
                    bakes.append(bake_face(ptex, uv, tile_w, samples=2))
                    groups.append(model_idx)

    ptexs, pluts, plut_cnt, bake_faces = index_bakes_lut4(bakes, groups=groups)
    painting_bytes = plut_cnt * 32 + sum(len(t.pixels) for t in ptexs)

    # Precompute world-space quad corners (TL, TR, BR, BL) facing +normal into the room.
    painting_quads = []
    for p in paintings:
        rad = math.radians(p.yaw_deg)
        nx, nz = math.sin(rad), math.cos(rad)
        rx, rz = math.cos(rad), -math.sin(rad)
        hw = p.width * 0.5
        if p.centered_y:
            y_bot = p.position[1] - p.height * 0.5
            y_top = p.position[1] + p.height * 0.5
        else:
            y_bot = p.position[1]
            y_top = p.position[1] + p.height
        cx = p.position[0] + nx * 0.6
        cz = p.position[2] + nz * 0.6
        tl = (cx - rx * hw, y_top, cz - rz * hw)
        tr = (cx + rx * hw, y_top, cz + rz * hw)
        br = (cx + rx * hw, y_bot, cz + rz * hw)
        bl = (cx - rx * hw, y_bot, cz - rz * hw)
        painting_quads.append((tl, tr, br, bl, bake_faces[flat_face[p.model_path]], p.room))

    # Proximity-ripple placements: state row 0 paintings draw their wave mesh
    # from the shared tile grid; the front WaveParams row is picked by width.
    wave_rows = castle_1f_wave_table(fs)
    ripple_paintings = []
    ripple_tiles = []
    ripple_waves = []
    for i, p in enumerate(paintings):
        if p.state != 0:
            continue
        if p.model_path not in tile_face_start:
            raise ValueError(f'{p.model_path} has no ripple tiles')
        row = _ripple_wave_row(p.param)
        amp, phase_step, wavelength, radius, duration = wave_rows[row]
        ripple_paintings.append(i)
        start = tile_face_start[p.model_path]
        ripple_tiles.extend(bake_faces[start:start + RIPPLE_GRID * RIPPLE_GRID])
        ripple_waves.append((
            _ds412_to_fx16(amp),
            phase_step,
            _ds412_to_fx16(wavelength),
            _ds412_to_fx16(radius),
            duration,
        ))
    ripple_bytes = sum(len(ptexs[j].pixels) for j in set(ripple_tiles))

    # Level-exit door meshes come from the generic LEVEL_DOOR actor kind.
    exit_doors = [d for d in objs.doors if d.is_level_exit]
    h_lines = [
        f'#define CASTLE_PAINTING_COUNT {len(painting_quads)}u',
        f'#define CASTLE_PAINTING_TEXTURE_COUNT {len(ptexs)}u',
        f'#define CASTLE_RIPPLE_COUNT {len(ripple_paintings)}u',
        f'#define CASTLE_RIPPLE_GRID {RIPPLE_GRID}u',
        '#define CASTLE_RIPPLE_CELLS (CASTLE_RIPPLE_GRID*CASTLE_RIPPLE_GRID)',
        f'#define CASTLE_RIPPLE_TILE_COUNT {len(ripple_tiles)}u',
        'extern stage_paintings_asset_t castle_paintings;',
    ]
    if ripple_paintings:
        h_lines += [
            'extern const uint8_t castle_ripple_paintings[CASTLE_RIPPLE_COUNT];',
            'extern const uint16_t castle_ripple_tiles[CASTLE_RIPPLE_TILE_COUNT];',
            'extern const stage_ripple_wave_t castle_ripple_waves[CASTLE_RIPPLE_COUNT];',
        ]

    ripple_c = []
    if ripple_paintings:
        ripple_c = [
            'const uint8_t castle_ripple_paintings[CASTLE_RIPPLE_COUNT]={',
            array(ripple_paintings), '};',
            'const uint16_t castle_ripple_tiles[CASTLE_RIPPLE_TILE_COUNT]={',
            array(ripple_tiles), '};',
            'const stage_ripple_wave_t castle_ripple_waves[CASTLE_RIPPLE_COUNT]={',
            ',\n'.join('{' + ','.join(str(v) for v in w) + '}' for w in ripple_waves), '};',
        ]

    c_lines = [
        'static const sat_vec3_t painting_dummy_verts[4]={{0,0,0},{65536,0,0},{65536,65536,0},{0,65536,0}};',
        'static const uint16_t painting_dummy_faces[4]={0,1,2,3};',
        'static const uint16_t painting_dummy_ftex[1]={0};',
    ]
    for i, t in enumerate(ptexs):
        c_lines.extend([f'static const uint8_t painting_pixels_{i}[]={{', array(t.pixels), '};'])
    c_lines.append('static const sat_model_texture_asset_t painting_textures[]={')
    for i, t in enumerate(ptexs):
        c_lines.append(
            f'{{.pixels=painting_pixels_{i},.width={t.width},.height={t.height},'
            f'.palette_slot={t.lut_slot},.flags=SAT_MODEL_TEXTURE_LUT4,.pixel_count={t.width * t.height}}},'
        )
    c_lines += [
        '};',
        'static const uint16_t painting_luts[]={', hex_array(pluts), '};',
        'static const sat_model_asset_t painting_model={.vertices=painting_dummy_verts,.vertex_count=4,'
        '.indices=painting_dummy_faces,.face_count=1,.face_texture_indices=painting_dummy_ftex,'
        f'.textures=painting_textures,.texture_count={len(ptexs)},.palettes_rgb555=0,.palette_count=0,'
        f'.palette_base=0,.luts_rgb555=painting_luts,.lut_count={plut_cnt}}};',
        'static const sat_quad3_t painting_quads[CASTLE_PAINTING_COUNT]={',
    ]
    for tl, tr, br, bl, _, _ in painting_quads:
        c_lines.append(f'{{.v={{{vec(tl)},{vec(tr)},{vec(br)},{vec(bl)}}}}},')
    c_lines += [
        '};',
        'static const uint8_t painting_tex_indices[CASTLE_PAINTING_COUNT]={',
        array([q[4] for q in painting_quads]), '};',
        'static const uint8_t painting_rooms[CASTLE_PAINTING_COUNT]={',
        array([q[5] for q in painting_quads]), '};',
        *ripple_c,
        f'static sat_vdp1_texture_t painting_runtime_textures[{len(ptexs)}u];',
        f'static sat_scene3d_material_t painting_runtime_materials[{len(ptexs)}u];',
    ]
    if ripple_paintings:
        c_lines.append(f'static stage_ripple_state_t painting_runtime_ripples[{len(ripple_paintings)}u];')
    ripple_storage = 'painting_runtime_ripples' if ripple_paintings else '0'
    c_lines += [
        'stage_paintings_asset_t castle_paintings={',
        '.data={',
        '.painting_count=CASTLE_PAINTING_COUNT,.paintings=painting_quads,',
        '.painting_rooms=painting_rooms,.painting_texture_indices=painting_tex_indices,',
        '.use_area_mask=1u,.ripple_count=CASTLE_RIPPLE_COUNT,',
        '.ripple_grid=CASTLE_RIPPLE_GRID,.ripple_cells=CASTLE_RIPPLE_CELLS,',
        '},',
        '.model=&painting_model,.textures=painting_runtime_textures,',
        '.materials=painting_runtime_materials,.ripple_storage=' + ripple_storage + ',',
        '.texture_count=CASTLE_PAINTING_TEXTURE_COUNT',
        '};',
    ]
    if ripple_paintings:
        c_lines[-5:-5] = [
            '.ripple_paintings=castle_ripple_paintings,.ripple_tiles=castle_ripple_tiles,',
            '.ripple_waves=castle_ripple_waves'
        ]
    return h_lines, c_lines, objs, {
        'castle_painting_count': len(painting_quads),
        'castle_painting_texture_bytes': painting_bytes,
        'castle_ripple_count': len(ripple_paintings),
        'castle_ripple_tile_count': len(ripple_tiles),
        'castle_ripple_texture_bytes': ripple_bytes,
        'castle_door_count': len(exit_doors),
        'castle_toad_count': len(objs.toads),
    }


def _face_area(vertices, face):
    p0, p1, p2 = vertices[face[0]], vertices[face[1]], vertices[face[2]]
    def tri_area(a, b, c):
        ex, ey, ez = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        fx_, fy_, fz_ = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        cx = ey * fz_ - ez * fy_
        cy = ez * fx_ - ex * fz_
        cz = ex * fy_ - ey * fx_
        return 0.5 * math.sqrt(cx * cx + cy * cy + cz * cz)
    area = tri_area(p0, p1, p2)
    if face[2] != face[3]:
        area += tri_area(p0, p2, vertices[face[3]])
    return area


def _kcl_water_surface(prisms, water_mask):
    """Return the dominant horizontal CLPS water surface and its triangles."""
    areas = Counter()
    triangles = {}
    for prism in prisms:
        if prism.attribute >= 32 or not (water_mask >> prism.attribute) & 1:
            continue
        vertices = prism.vertices
        y = round(vertices[0][1], 3)
        if prism.normal[1] < 0.5 or any(abs(v[1] - y) >= 1e-3 for v in vertices):
            continue
        areas[y] += _face_area(vertices, (0, 1, 2, 2))
        triangles.setdefault(y, []).append(vertices)
    if not areas:
        return None, ()
    y = max(areas, key=areas.get)
    return y, triangles[y]


# Some stages model their water as a placed actor with its own KCL instead of
# as stage collision. Castle Grounds is the first: the original moat is the
# MC_WATER actor (ov009 daObjMcWater_c), whose KCL is a flat rectangle at the
# actor's local y=-6.4, wide enough to cover the whole map. Its prisms are
# merged into the stage collision under a free CLPS index marked as water, so
# the existing swim, tint and water-plane code sees exactly the original
# surface.
WATER_ACTOR_KCL = {'MC_WATER': 'data/special_obj/mc_water/mc_water.kcl'}


def _transform_water_prism(prism, position, yaw_deg, attribute):
    """Move/rotate an actor-local KCL prism into stage space."""
    px, py, pz = position
    if yaw_deg % 360 == 0:
        def point(v):
            return (v[0] + px, v[1] + py, v[2] + pz)
        def direction(v):
            return v
    else:
        a = math.radians(yaw_deg)
        c, s = math.cos(a), math.sin(a)
        def point(v):
            return (v[0] * c - v[2] * s + px, v[1] + py, v[0] * s + v[2] * c + pz)
        def direction(v):
            return (v[0] * c - v[2] * s, v[1], v[0] * s + v[2] * c)
    return Prism(tuple(point(v) for v in prism.vertices), direction(prism.normal),
                 tuple(direction(e) for e in prism.edges), prism.extent, attribute)


def _merge_water_actors(fs: Filesystem, stage: str, prisms, water_mask, star=1):
    """Append placed MC_WATER-style actor collision to a stage's prisms.

    Returns (prisms, water_mask). A stage without such actors is unchanged.
    The first free CLPS attribute below 32 is reserved for the actor water so
    its attribute 0 prism does not turn every stage attribute-0 floor into
    water.
    """
    placements = actor_placements(fs, stage, list(WATER_ACTOR_KCL), star=star)
    if not any(placements.values()):
        return prisms, water_mask
    used = {p.attribute for p in prisms if p.attribute < 32}
    attribute = next((i for i in range(32) if i not in used), None)
    if attribute is None:
        raise ValueError(f'{stage}: no free CLPS attribute for actor water')
    merged = list(prisms)
    for actor, kcl_path in WATER_ACTOR_KCL.items():
        actor_prisms = decode_kcl(fs.read(kcl_path))
        for x, y, z, yaw in placements.get(actor, ()):
            merged.extend(_transform_water_prism(p, (x, y, z), yaw, attribute)
                          for p in actor_prisms)
    return merged, water_mask | (1 << attribute)


# The original MC_WATER surface is animated by a BTA file (dExtAnmTexSRT_c):
# its single material's texture-SRT translation advances every frame, so the
# 32x32 repeat water texture scrolls diagonally. daObjMcWater_c lives in
# overlay 9 (ov009). The decomp names the BTA data_ov009_02112bc4, but that is
# a build-space address; in the retail overlay the BTA begins at file offset
# 0x1a24 (verified by the 91-frame header and the 0x2107854-family pointers).
MC_WATER_OVERLAY_ID = 9
MC_WATER_BTA_OFFSET = 0x1A24
MC_WATER_BMD = 'data/special_obj/mc_water/mc_water.bmd'
# Number of phase-shifted LUT4 textures baked for the diagonal scroll. The
# renderer walks this ring at the BTA's per-frame step.
WATER_PHASES = 16


def _emit_water_texture(fs: Filesystem):
    """Bake the original MC_WATER texture and its BTA scroll as C arrays.

    Returns (header_lines, code_lines, info) where info drives the generated
    CASTLE_WATER_* defines. The texture is the model's only material texture,
    quantized to VDP1 LUT4 exactly like the rest of the castle; the scroll is
    the BTA's per-frame (transS, transT) pair, which the runtime adds to the
    texture matrix every frame.

    Because the Saturn's scene3d quad path always maps a whole texture to a
    quad (no per-quad UV sub-rect), the diagonal scroll is baked into a small
    ring of phase-shifted LUT4 textures. The renderer walks the ring one entry
    per frame, exactly reproducing the DS texture-matrix translation while
    staying inside the lib-saturn quad API.
    """
    from sm64ds_pipeline.bta import load_bta

    bmd = convert_bmd(fs.read(MC_WATER_BMD))
    tex = next((t for t in bmd.material_textures if t is not None), None)
    if tex is None:
        raise ValueError('mc_water.bmd has no texture')
    baked, luts, lut_count, _ = index_bakes_lut4([BakedTexture(tex.width, tex.height, tex.pixels)],
                                                  groups=[0])
    lut4 = baked[0]

    anim = load_bta(fs, MC_WATER_OVERLAY_ID, MC_WATER_BTA_OFFSET)
    # The five animated slots are scaleS, scaleT, rotation, transS, transT.
    # Castle water holds scale/rotation fixed and scrolls translation.
    trans = [(f[3], f[4]) for f in anim.frames]
    scale_s, scale_t, rotation = anim.frames[0][:3]
    step_s = trans[1][0] - trans[0][0] if len(trans) > 1 else 0
    step_t = trans[1][1] - trans[0][1] if len(trans) > 1 else 0

    # Bake one ring of phase-shifted copies of the LUT4 texture. Phase p shows
    # the source shifted diagonally by round(p * tex / WATER_PHASES) texels,
    # wrapping at the texture edge (the source repeats). The renderer cycles
    # the ring at the BTA's per-frame step so the surface scrolls diagonally.
    phases = WATER_PHASES
    tw, th = tex.width, tex.height
    src = tex.pixels
    phase_pixels = []
    for p in range(phases):
        # Shift each destination texel back along the (1,1) diagonal by p tiles.
        shift = (p * tw) // phases
        rows = []
        for y in range(th):
            for x in range(tw):
                sx = (x - shift) % tw
                sy = (y - shift) % th
                rows.append(src[sy * tw + sx])
        phase_pixels.append(BakedTexture(tw, th, tuple(rows)))
    phase_baked, phase_luts, phase_lut_count, _ = index_bakes_lut4(phase_pixels, groups=[0] * phases)

    header = [
        '#define CASTLE_WATER_TEXTURE_AVAILABLE 1',
        f'#define CASTLE_WATER_TEX_WIDTH {lut4.width}u',
        f'#define CASTLE_WATER_TEX_HEIGHT {lut4.height}u',
        f'#define CASTLE_WATER_TEX_LUT {lut_count}u',
        f'#define CASTLE_WATER_TEX_FRAMES {len(anim.frames)}u',
        f'#define CASTLE_WATER_TEX_SCALE_S {scale_s}u',
        f'#define CASTLE_WATER_TEX_SCALE_T {scale_t}u',
        f'#define CASTLE_WATER_TEX_ROTATION {rotation}u',
        f'#define CASTLE_WATER_TEX_STEP_S {step_s}u',
        f'#define CASTLE_WATER_TEX_STEP_T {step_t}u',
        f'#define CASTLE_WATER_TEX_PHASES {phases}u',
        f'#define CASTLE_WATER_TEX_PHASE_LUT {phase_lut_count}u',
        'extern const uint8_t castle_water_pixels[CASTLE_WATER_TEX_PHASES][CASTLE_WATER_TEX_WIDTH * CASTLE_WATER_TEX_HEIGHT / 2];',
        'extern const uint16_t castle_water_lut[CASTLE_WATER_TEX_PHASE_LUT * 16];',
    ]
    code = [
        '/* Original MC_WATER (ov009 daObjMcWater_c) texture and BTA scroll. */',
        'const uint8_t castle_water_pixels[CASTLE_WATER_TEX_PHASES]'
        '[CASTLE_WATER_TEX_WIDTH * CASTLE_WATER_TEX_HEIGHT / 2]={',
    ]
    for p in range(phases):
        code.append('{')
        code.append(array(phase_baked[p].pixels))
        code.append('},')
    code.append('};')
    code += ['const uint16_t castle_water_lut[CASTLE_WATER_TEX_PHASE_LUT * 16]={',
             hex_array(phase_luts), '};']
    info = {
        'texture_size': [lut4.width, lut4.height],
        'lut_count': lut_count,
        'phases': phases,
        'bta_frames': len(anim.frames),
        'bta_scale': [scale_s, scale_t],
        'bta_rotation': rotation,
        'bta_step': [step_s, step_t],
        'bta_trans_first': list(trans[0]),
        'bta_trans_last': list(trans[-1]),
    }
    return header, code, info


def _compact_rooms(vertices, faces, uvs, materials, origins, source_sets, face_rooms, colors, room_count):
    """Order faces and vertices into contiguous per-room slices for fast O(1) room culling."""
    order = sorted(range(len(faces)), key=lambda i: (face_rooms[i], i))
    new_vertices = []
    new_faces = []
    new_uvs = []
    new_materials = []
    new_origins = []
    new_source_sets = []
    new_face_rooms = []
    new_colors = [] if colors is not None else None
    room_first = [0] * room_count
    room_count_arr = [0] * room_count
    room_vfirst = [0] * room_count
    room_vcount = [0] * room_count
    room_min = [(0.0, 0.0, 0.0)] * room_count
    room_max = [(0.0, 0.0, 0.0)] * room_count

    by_room = [[] for _ in range(room_count)]
    for idx in order:
        r = face_rooms[idx]
        if not 0 <= r < room_count:
            raise ValueError(f'room index {r} out of range 0..{room_count - 1}')
        by_room[r].append(idx)

    for r in range(room_count):
        room_first[r] = len(new_faces)
        room_vfirst[r] = len(new_vertices)
        vmap = {}
        r_pts = []
        for idx in by_room[r]:
            f = faces[idx]
            remapped = []
            for vi in f:
                if vi not in vmap:
                    vmap[vi] = len(new_vertices)
                    pt = vertices[vi]
                    new_vertices.append(pt)
                    r_pts.append(pt)
                remapped.append(vmap[vi])
            new_faces.append(tuple(remapped))
            new_uvs.append(uvs[idx])
            new_materials.append(materials[idx])
            new_origins.append(origins[idx])
            new_source_sets.append(source_sets[idx])
            new_face_rooms.append(r)
            if new_colors is not None:
                new_colors.append(colors[idx])
        room_count_arr[r] = len(new_faces) - room_first[r]
        room_vcount[r] = len(new_vertices) - room_vfirst[r]
        if r_pts:
            room_min[r] = tuple(min(p[k] for p in r_pts) for k in range(3))
            room_max[r] = tuple(max(p[k] for p in r_pts) for k in range(3))

    return (
        new_vertices, new_faces, new_uvs, new_materials, new_origins, new_source_sets,
        new_face_rooms, new_colors,
        (room_first, room_count_arr, room_vfirst, room_vcount, room_min, room_max),
    )


def _xz_near_polygon(x, z, poly, tolerance):
    """Whether (x, z) lies in the convex XZ polygon or within `tolerance` of its edges."""
    sides = []
    near = False
    for (ax, az), (bx, bz) in zip(poly, poly[1:] + poly[:1]):
        ex, ez = bx - ax, bz - az
        sides.append(ex * (z - az) - ez * (x - ax))
        length = ex * ex + ez * ez
        t = 0.0 if length == 0 else max(0.0, min(1.0, ((x - ax) * ex + (z - az) * ez) / length))
        near = near or math.hypot(ax + t * ex - x, az + t * ez - z) <= tolerance
    return near or all(v >= 0 for v in sides) or all(v <= 0 for v in sides)


def _stage_room_doors(level):
    """Read internal door placements from any stage's decoded level lists."""
    doors = []
    seen = set()
    lists = [(None, level.level_lists), *enumerate(level.area_lists)]
    for _area, obj_lists in lists:
        for obj_list in obj_lists:
            if obj_list.category != 9:
                continue
            for x, y, z, ry, p1, p2 in obj_list.records:
                in_area = (p1 >> 12) & 0xF
                out_area = (p1 >> 8) & 0xF
                if in_area >= level.area_count or out_area >= level.area_count:
                    continue
                pos = (x * DS_TO_SATURN_SCALE, y * DS_TO_SATURN_SCALE,
                       z * DS_TO_SATURN_SCALE)
                key = (pos, ry, in_area, out_area, p2)
                if key in seen:
                    continue
                seen.add(key)
                doors.append(DoorPlacement(
                    position=pos,
                    yaw_deg=round(ry * 360.0 / 65536.0) % 360,
                    in_area=in_area,
                    out_area=out_area,
                    door_type=p2,
                    is_level_exit=p2 in (1, 6, 7),
                ))
    return doors


def _compact_chunks(vertices, faces, uvs, materials, origins, source_sets, colors, cell_size, layers=None):
    """Partition world faces into non-empty XZ spatial grid chunks for 6-plane frustum culling.

    With `layers`, a chunk also holds faces of one layer only, so the runtime can
    give each layer its own painter pass."""
    if cell_size <= 0:
        raise ValueError('chunk_size must be positive')
    cells = {}
    face_chunks = []
    for n, f in enumerate(faces):
        pts = [vertices[i] for i in (f[:3] if f[2] == f[3] else f)]
        cx = sum(p[0] for p in pts) / len(pts)
        cz = sum(p[2] for p in pts) / len(pts)
        key = (math.floor(cx / cell_size), math.floor(cz / cell_size), layers[n] if layers else 0)
        cid = cells.get(key)
        if cid is None:
            cid = len(cells)
            cells[key] = cid
        face_chunks.append(cid)
    if len(cells) > 255:
        raise ValueError(f'chunk count {len(cells)} exceeds uint8_t runtime index limit')
    return _compact_rooms(
        vertices, faces, uvs, materials, origins, source_sets, face_chunks, colors, len(cells)
    )


def _compute_room_portals(vertices, faces, face_rooms, n_rooms, doors=()):
    """Compute exact doorway portals (center_pos, room_a, room_b) from internal doors."""
    room_pts = [set() for _ in range(n_rooms)]
    for face, r in zip(faces, face_rooms):
        for vi in face:
            room_pts[r].add(vertices[vi])
    portals = []
    for d in doors:
        if d.is_level_exit:
            continue
        p = d.position
        dists = []
        for r in range(n_rooms):
            if not room_pts[r]:
                continue
            md = min(math.dist(p, q) for q in room_pts[r])
            dists.append((md, r))
        dists.sort()
        if len(dists) >= 2:
            ra, rb = dists[0][1], dists[1][1]
            if ra > rb:
                ra, rb = rb, ra
            center = (p[0], p[1] + 8.0, p[2])
            portals.append((center, ra, rb))
    return portals


def _compute_room_adjacency(room_min, room_max, doors=(), portals=()):
    """Compute per-room adjacency bitmask from actual internal doorway portals."""
    n = len(room_min)
    if n > 32:
        raise ValueError(f'room count {n} exceeds uint32_t visibility-mask limit')
    adj = [1 << r for r in range(n)]
    if portals:
        for _, a, b in portals:
            adj[a] |= 1 << b
            adj[b] |= 1 << a
        return adj
    pad = 4.0
    for d in doors:
        if d.is_level_exit:
            continue
        linked = set()
        if 0 <= d.in_area < n:
            linked.add(d.in_area)
        if 0 <= d.out_area < n:
            linked.add(d.out_area)
        for r in range(n):
            if all(room_min[r][k] - pad <= d.position[k] <= room_max[r][k] + pad for k in range(3)):
                linked.add(r)
        for a in linked:
            for b in linked:
                adj[a] |= 1 << b
    return adj


def prepare(rom: Path, out: Path, tile_size=16, split_edge=0, sdk_split=0,
            sdk_path=None, split_radius=96, adaptive_faces=0, texture_budget=96 * 1024,
            texture_samples=1, refine_faces=(), refine_grid=0, refine_manifest=None,
            adaptive_priorities=None, stitch_sources=(), stitch_cross_sources=(),
            pack_split_quads=False, vertex_colors=False, merge_quads=False, lut4=False,
            max_edge=0.0, max_edge_radius=0.0, max_tile_size=48, stage='main_castle',
            chunk_size=0.0, warp_target='', with_intro_props=False, actors=None, spawn=None,
            water_layers=False, spawn_yaw=None, manual_water_y=None,
            manual_water_region=None):
    if stage not in SUPPORTED_STAGES:
        raise ValueError(f'unsupported stage: {stage}')
    fs = Filesystem.from_file(rom)
    level_data = read_level(fs, stage)
    stage_area_count = level_data.area_count
    is_castle_1f = stage == 'castle_1f'
    is_interior = BY_NAME[stage].profile in ('indoor', 'arena')
    stage_entrance = stage_bin = None
    if spawn and is_castle_1f:   # test builds: x z y in Saturn units
        stage_entrance = (spawn[0], spawn[2], spawn[1], (spawn_yaw or 0) % 360)
    sky_model = 'data/vrbox/vr02.bmd'
    if stage not in ('main_castle', 'castle_1f'):
        lv = level_data
        e = lv.lists(1)[0].records[0]   # entrance 0: (id, x, y, z, rx, ry, rz, param)
        k = DS_TO_SATURN_SCALE
        stage_entrance = (e[1] * k, e[2] * k, e[3] * k, round(e[5] * 360 / 65536) % 360)
        if (spawn):   # test builds: x z y in Saturn units
            stage_entrance = (spawn[0], spawn[2], spawn[1], stage_entrance[3])
        stage_bin = BY_NAME[stage].bin
        if lv.skybox_id:
            sky_model = f'data/vrbox/vr{lv.skybox_id + 1:02d}.bmd'   # sky table: id k -> vr(k+1)
    bmd_path = f'data/stage/{stage}/{stage}_all.bmd'
    kcl_path = f'data/stage/{stage}/{stage}.kcl'
    m = convert_bmd(fs.read(bmd_path))
    if len(m.bones) != stage_area_count:
        raise ValueError(f'{stage} area count {stage_area_count} does not match model area bones {len(m.bones)}')
    refine_grids = {}
    refine_axes = {}
    if refine_manifest is not None:
        expected = json.loads(refine_manifest.read_text())
        if refine_faces:
            raise ValueError('choose a refinement manifest or explicit face IDs')
        refine_faces = []
        for entry in expected:
            i = entry['face']
            if not 0 <= i < len(m.faces) or list(m.faces[i]) != entry['vertices'] or list(m.face_provenance[i]) != entry['provenance']:
                raise ValueError(f'refinement face {i} does not match source model')
            refine_faces.append(i)
            if 'grid' in entry:
                refine_grids[i] = entry['grid']
            if 'axes' in entry:
                refine_axes[i] = entry['axes']
    out.mkdir(parents=True, exist_ok=True)
    # Face IDs survive material baking; retain the original source stream and
    # primitive type for matching diagnostic captures to the decoded model.
    (out / 'castle_face_provenance.json').write_text(json.dumps([
        {'face': i, 'group': group, 'display_list': display_list, 'material': material,
         'primitive': primitive, 'vertices': m.faces[i], 'uv': m.face_uvs[i]}
        for i, (group, display_list, material, primitive) in enumerate(m.face_provenance)
    ], indent=2) + '\n')
    prisms = decode_kcl(fs.read(kcl_path))
    vertices = [tuple(c * (1 << m.scale_shift) * 64 / 4096 for c in (v.x, v.y, v.z)) for v in m.vertices]
    faces, uvs, materials = m.faces, m.face_uvs, m.face_materials
    face_rooms = list(m.face_rooms) if m.face_rooms else [0] * len(faces)
    colors = m.face_colors if vertex_colors and m.face_colors else None
    origins = list(range(len(faces)))
    source_sets = [(i,) for i in range(len(faces))]

    if split_edge and sdk_split:
        raise ValueError('choose one subdivision strategy')
    if water_layers and (is_interior or chunk_size <= 0):
        raise ValueError('water layers need an exterior stage with --chunk-size')
    if refine_faces and not sdk_split:
        raise ValueError('face refinement requires SDK splitting')
    if pack_split_quads and not sdk_split:
        raise ValueError('quad packing requires SDK splitting')

    merged_quad_count = 0
    if merge_quads:
        pre_count = len(faces)
        pre_rooms = face_rooms
        faces, uvs, materials, merged_cols, origins, source_sets = merge_coplanar_quads(
            vertices, faces, uvs, materials, colors=colors, origins=origins,
            rooms=pre_rooms if stage_area_count > 1 else None,
        )
        face_rooms = [pre_rooms[o] for o in origins]
        if colors is not None:
            colors = merged_cols
        merged_quad_count = pre_count - len(faces)
        if refine_faces:
            raw_refine = set(refine_faces)
            new_refine = []
            new_grids = {}
            new_axes = {}
            for idx, srcs in enumerate(source_sets):
                hit = [s for s in srcs if s in raw_refine]
                if not hit:
                    continue
                new_refine.append(idx)
                grids = [refine_grids[s] for s in hit if s in refine_grids]
                if grids:
                    new_grids[idx] = min(grids)
                axes_set = set()
                for s in hit:
                    if s in refine_axes:
                        axes_set.update(refine_axes[s])
                if axes_set:
                    new_axes[idx] = ''.join(a for a in 'xyz' if a in axes_set)
            refine_faces = new_refine
            refine_grids = new_grids
            refine_axes = new_axes

    if not is_interior and max_edge > 0:
        # Subtract raised hedge box footprints (mat 8, 19 tops) from underlying
        # continuous grass ground (mat 3) so buried grass cannot sort over hedge
        # walls under Saturn's average-depth painter sort.
        hedge_boxes = []
        seen_boxes = set()
        for f, mat in zip(faces, materials):
            if mat not in (8, 19):
                continue
            pts = [vertices[vi] for vi in (f[:3] if f[2] == f[3] else f)]
            ys = [p[1] for p in pts]
            if max(ys) - min(ys) > 0.1:
                continue
            xs = [p[0] for p in pts]
            zs = [p[2] for p in pts]
            box = (min(xs), max(xs), min(zs), max(zs), max(ys))
            key = tuple(round(v, 2) for v in box)
            if key not in seen_boxes and box[1] - box[0] > 1.0 and box[3] - box[2] > 1.0:
                seen_boxes.add(key)
                hedge_boxes.append(box)
        if hedge_boxes:
            pre_len = len(faces)
            vertices, faces, uvs, materials, origins, source_sets, colors = cut_faces_against_boxes(
                vertices, faces, uvs, materials, origins, source_sets,
                target_materials={3}, boxes=hedge_boxes, colors=colors,
            )
            face_rooms = [0] * len(faces)

    def is_water(f, mat):
        # Water: a translucent horizontal face.
        return (((m.material_flags[mat] >> 16) & 31) < 31
                and len({round(vertices[i][1], 3) for i in f}) == 1)

    slippery_mask, water_mask = extract_clps_masks(
        fs, CASTLE_1F_OVERLAY_ID if is_castle_1f else
        CASTLE_GROUNDS_OVERLAY_ID if stage_entrance is None else stage_overlay(fs, stage)
    )
    clps_overlay = (CASTLE_1F_OVERLAY_ID if is_castle_1f else
                    CASTLE_GROUNDS_OVERLAY_ID if stage_entrance is None else stage_overlay(fs, stage))
    cam_clps = extract_clps_camera(fs, clps_overlay)
    try:
        cam_views = view_types(fs, stage)
    except Exception:
        cam_views = []
    water_y = None
    water_cut = 0
    water_plane_bounds = None
    if water_layers and not is_interior and manual_water_y is None:
        prisms, water_mask = _merge_water_actors(fs, stage, prisms, water_mask)
    if water_layers and not is_interior:
        # The main water surface is the height with the most water area. With the
        # camera above it, no face wholly below it can be in front of one that
        # reaches above it, so the runtime draws those first, then the water.
        # A face that crosses it under the water (a rock, the shore) is cut there,
        # or its submerged half would draw over the water. Elsewhere no water
        # covers such a face, so it stays whole with the dry world.
        #
        # The authoritative water height is the KCL water surface (the CLPS
        # water bit): that is what the swim logic uses. The model's water-material
        # faces can sit at a different height (the garden's visual stream is at
        # y=0 while the swim pond is at y=3.2), so prefer the KCL when it has
        # water. Fall back to the model's water faces for stages whose water is
        # only in the model.
        areas = Counter()
        for f, mat in zip(faces, materials):
            if is_water(f, mat):
                areas[round(vertices[f[0]][1], 3)] += _face_area(vertices, f)
        water_y, water_triangles = _kcl_water_surface(prisms, water_mask)
        if manual_water_y is not None:
            water_y = manual_water_y
            water_triangles = []
            if manual_water_region is not None:
                x0, x1, z0, z1 = manual_water_region
                surface = [[(x0, z0), (x1, z0), (x1, z1), (x0, z1)]]
                water_plane_bounds = (x0, x1, z0, z1)
            else:
                surface = []
        else:
            surface = None
        if water_y is None and areas:
            water_y = max(areas, key=areas.get)
        if water_y is not None:
            if surface is None:
                surface = [[(vertices[i][0], vertices[i][2]) for i in (f[:3] if f[2] == f[3] else f)]
                           for f, mat in zip(faces, materials)
                           if is_water(f, mat) and abs(vertices[f[0]][1] - water_y) < 1e-3]
            if not surface and water_triangles:
                surface = [[(v[0], v[2]) for v in t] for t in water_triangles]
                xs, zs = zip(*(v for t in surface for v in t))
                water_plane_bounds = (min(xs), max(xs), min(zs), max(zs))
            cut = set()
            for n, f in enumerate(faces):
                below = [vertices[i] for i in f if vertices[i][1] < water_y - 1e-3]
                if below and any(vertices[i][1] > water_y + 1e-3 for i in f):
                    x = sum(p[0] for p in below) / len(below)
                    z = sum(p[2] for p in below) / len(below)
                    if any(_xz_near_polygon(x, z, poly, 2.0) for poly in surface):
                        cut.add(n)
            room_of = dict(zip(origins, face_rooms))
            vertices, faces, uvs, materials, origins, source_sets, colors = cut_faces_at_height(
                vertices, faces, uvs, materials, origins, source_sets, water_y, cut, colors=colors,
            )
            face_rooms = [room_of[o] for o in origins]
            water_cut = len(cut)

    def water_layer(f, mat):
        if is_water(f, mat) and abs(vertices[f[0]][1] - water_y) < 1e-3:
            return 1
        return 0 if max(vertices[i][1] for i in f) <= water_y + 1e-3 else 2

    split_center = (-64, 16) if is_castle_1f else (0, 256)
    if sdk_split:
        if sdk_path is None:
            raise ValueError('SDK splitting requires --libsaturn-source')
        pre_origins = origins
        pre_source_sets = source_sets
        pre_rooms = face_rooms
        if colors is not None:
            vertices, faces, uvs, materials, split_origins, colors = split_nearby(
                vertices, faces, uvs, materials, sdk_path,
                center=split_center, radius=split_radius, cell_size=sdk_split,
                refine_faces=refine_faces, refine_cell_size=refine_grid,
                refine_grids=refine_grids, refine_axes=refine_axes,
                pack_quads=pack_split_quads, colors=colors,
                max_edge=max_edge, max_edge_radius=max_edge_radius,
            )
        else:
            vertices, faces, uvs, materials, split_origins = split_nearby(
                vertices, faces, uvs, materials, sdk_path,
                center=split_center, radius=split_radius, cell_size=sdk_split,
                refine_faces=refine_faces, refine_cell_size=refine_grid,
                refine_grids=refine_grids, refine_axes=refine_axes,
                pack_quads=pack_split_quads,
                max_edge=max_edge, max_edge_radius=max_edge_radius,
            )
        origins = [pre_origins[o] for o in split_origins]
        source_sets = [pre_source_sets[o] for o in split_origins]
        face_rooms = [pre_rooms[o] for o in split_origins]
        (out / 'castle_split_origins.json').write_text(json.dumps(origins) + '\n')
    elif split_edge:
        pre_rooms = face_rooms
        vertices, faces, uvs, materials, origins = split_large_faces(vertices, faces, uvs, materials, split_edge)
        source_sets = [(o,) for o in origins]
        face_rooms = [pre_rooms[o] for o in origins]
        (out / 'castle_split_origins.json').write_text(json.dumps(origins) + '\n')
    elif max_edge > 0:
        pre_origins = origins
        pre_source_sets = source_sets
        pre_rooms = face_rooms
        if is_interior:
            sub_kw = {'high_y': 60.0, 'high_max_edge': max_edge * 2.0}
        else:
            # Fine bilinear quads everywhere Mario can walk (including west hedge maze);
            # keep distant outer mountains, upper spires, and deep moat walls compact.
            sub_kw = {
                'play_box': (-455.0, 360.0, -20.0, 90.0, -240.0, 430.0),
                'outside_max_edge': 160.0,
                'material_max_edges': {9: 24.0, 18: 24.0},
            }
        if colors is not None:
            vertices, faces, uvs, materials, split_origins, colors = split_long_edges(
                vertices, faces, uvs, materials, max_edge, colors=colors, **sub_kw
            )
        else:
            vertices, faces, uvs, materials, split_origins = split_long_edges(
                vertices, faces, uvs, materials, max_edge, **sub_kw
            )
        origins = [pre_origins[o] for o in split_origins]
        source_sets = [pre_source_sets[o] for o in split_origins]
        face_rooms = [pre_rooms[o] for o in split_origins]
        (out / 'castle_split_origins.json').write_text(json.dumps(origins) + '\n')

    room_meta = None
    chunk_meta = None
    face_chunks = None
    if stage_area_count > 1:
        (vertices, faces, uvs, materials, origins, source_sets,
         face_rooms, colors, room_meta) = _compact_rooms(
            vertices, faces, uvs, materials, origins, source_sets, face_rooms, colors, len(m.bones)
        )
    elif not is_interior and chunk_size > 0:
        (vertices, faces, uvs, materials, origins, source_sets,
         face_chunks, colors, chunk_meta) = _compact_chunks(
            vertices, faces, uvs, materials, origins, source_sets, colors, chunk_size,
            layers=[water_layer(f, mat) for f, mat in zip(faces, materials)] if water_y is not None else None,
        )

    def bake_castle(size):
        bakes = []
        for idx, (material, uv) in enumerate(zip(materials, uvs)):
            tex = m.material_textures[material]
            col = colors[idx] if colors is not None else None
            bakes.append(
                bake_face(tex, uv, size, samples=texture_samples, colors=col)
                if tex else BakedTexture(size, size, ((180, 180, 180, 255),) * (size * size))
            )
        return index_bakes(bakes)

    high_faces = []
    luts = ()
    lut_count = 0
    palette = ()
    tile_size_hist = {}
    if lut4:
        sources = [m.material_textures[mat] for mat in materials]
        if any(tex is None for tex in sources):
            # A material with no texture is a flat-colour face (the garden has
            # one). Bake a 1x1 grey source for it so the LUT4 path stays total.
            sources = [tex if tex is not None else SourceTexture(1, 1, ((180, 180, 180, 255),))
                       for tex in sources]
        priorities = json.loads(adaptive_priorities.read_text()) if adaptive_priorities else None
        if isinstance(priorities, dict):
            source_priorities = {int(face): weight for face, weight in priorities.items()}
            if any(face < 0 or face >= len(m.faces) for face in source_priorities):
                raise ValueError('adaptive priority references an unknown source face')
            priorities = [max(source_priorities.get(s, 1) for s in srcs) for srcs in source_sets]
        areas = [_face_area(vertices, f) for f in faces]
        textures, luts, lut_count, face_textures, sizes = adaptive_lut4_bakes(
            sources, uvs, materials, colors=colors,
            byte_budget=texture_budget, samples=texture_samples,
            priorities=priorities, face_areas=areas, max_size=max_tile_size,
        )
        tile_size_hist = {f'{w}x{h}': c for (w, h), c in sorted(Counter(sizes).items())}
        high_faces = [i for i, (w, h) in enumerate(sizes) if w > 8 or h > 8]
        pixels = lut_count * 32 + sum(len(t.pixels) for t in textures)
        max_budget = max(192 * 1024, texture_budget)
        if pixels > max_budget:
            raise ValueError('castle exceeds resident texture budget')
    elif adaptive_faces:
        sources = [m.material_textures[mat] for mat in materials]
        if any(tex is None for tex in sources):
            raise ValueError('adaptive castle baking requires textured faces')
        priorities = json.loads(adaptive_priorities.read_text()) if adaptive_priorities else None
        if isinstance(priorities, dict):
            # Source-face weights apply to every piece generated by subdivision.
            # Older priority files remain ordered by render face.
            source_priorities = {int(face): weight for face, weight in priorities.items()}
            if any(face < 0 or face >= len(m.faces) for face in source_priorities):
                raise ValueError('adaptive priority references an unknown source face')
            priorities = [max(source_priorities.get(s, 1) for s in srcs) for srcs in source_sets]
        textures, palette, face_textures, high_faces = adaptive_bakes(
            sources, uvs,
            high_face_limit=adaptive_faces, byte_budget=texture_budget, samples=texture_samples,
            priorities=priorities, stitch_faces=faces, stitch_origins=origins,
            stitch_sources=stitch_sources, stitch_cross_sources=stitch_cross_sources,
        )
        tile_size = 8
        pixels = sum(len(t.pixels) for t in textures)
        if pixels > 192 * 1024:
            raise ValueError('castle exceeds resident texture budget')
    else:
        if stitch_sources or stitch_cross_sources:
            raise ValueError('edge stitching requires adaptive bakes')
        textures, palette, face_textures = bake_castle(tile_size)
        # Correct repeat modes reveal more distinct terrain tiles. Bound their
        # residency so face textures cannot consume the actor's RAM/VRAM budget.
        if sum(len(t.pixels) for t in textures) > 192 * 1024 and tile_size > 8:
            tile_size = 8
            textures, palette, face_textures = bake_castle(tile_size)
        pixels = sum(len(t.pixels) for t in textures)
        if pixels > 192 * 1024:
            raise ValueError('castle exceeds resident texture budget')

    out.mkdir(parents=True, exist_ok=True)
    # The world-space castle transform is identity. Keep a compact candidate
    # list for support-plane tests, using the same fixed-point coordinates
    # emitted to the Saturn asset rather than approximate float comparisons.
    flat_faces = [i for i, face in enumerate(faces)
                  if len({fx(vertices[index][1]) for index in face}) == 1]
    planes = support_planes(vertices, faces)
    header = ['#pragma once', '#include <saturn/model3d.h>', '#include <saturn/collide3d.h>', '#include "player/player.h"', '#include "stage/descriptor.h"', '#include "stage/paintings.h"', '#include "stage/props.h"']
    # Below the lowest collision/model vertex there is nothing to land on: reset.
    header += [f'#define CASTLE_VERTEX_COUNT {len(vertices)}u', f'#define CASTLE_FACE_COUNT {len(faces)}u',
               '#define CASTLE_FACE_SOURCE_AVAILABLE 1',
               '#define CASTLE_FLAT_FACE_LIST_AVAILABLE 1',
               f'#define CASTLE_FLAT_FACE_COUNT {len(flat_faces)}u',
               f'#define CASTLE_TEXTURE_COUNT {len(textures)}u', 'extern const sat_model_asset_t castle_model;',
               'extern const sm64ds_collision_t castle_collision;',
               'extern const uint16_t castle_face_source[CASTLE_FACE_COUNT];',
               'extern const uint16_t castle_flat_faces[];',
               'extern const uint16_t castle_support_faces[];',
               'extern const sat_vec3_t castle_support_normals[];',
               'extern const uint8_t castle_double_sided[CASTLE_FACE_COUNT];',
               'extern const uint8_t castle_polygon_alpha[CASTLE_FACE_COUNT];']
    code = ['#include "stage_data.h"', '/* Private ROM-derived data. Never commit. */',
            'static const sat_vec3_t vertices[]={', ',\n'.join(vec(v) for v in vertices), '};',
            'static const uint16_t faces[]={', array([i for face in faces for i in face]), '};',
            'const uint16_t castle_face_source[]={', array(origins), '};',
            'const uint16_t castle_flat_faces[]={', array(flat_faces or [0]), '};',
            'const uint16_t castle_support_faces[]={', array([f for f, _ in planes] or [0]), '};',
            'const sat_vec3_t castle_support_normals[]={',
            ',\n'.join('{' + ','.join(map(str, n)) + '}' for _, n in planes) if planes else '{0,0,0}', '};',
            'const uint8_t castle_double_sided[]={',
            array([int((m.material_flags[mat] & 0xc0) == 0xc0) for mat in materials]), '};',
            'const uint8_t castle_polygon_alpha[]={',
            array([(m.material_flags[mat] >> 16) & 31 for mat in materials]), '};']
    for i, t in enumerate(textures):
        code.extend([f'static const uint8_t pixels_{i}[]={{', array(t.pixels), '};'])
    code += ['static const sat_model_texture_asset_t textures[]={']
    if lut4:
        for i, t in enumerate(textures):
            code.append(
                f'{{.pixels=pixels_{i},.width={t.width},.height={t.height},'
                f'.palette_slot={t.lut_slot},.flags=SAT_MODEL_TEXTURE_LUT4,.pixel_count={t.width * t.height}}},'
            )
        code += ['};', 'static const uint16_t luts[]={', hex_array(luts), '};',
                 'static const uint16_t face_textures[]={', array(face_textures), '};',
                 'const sat_model_asset_t castle_model={.vertices=vertices,',
                 f'.vertex_count={len(vertices)},.indices=faces,.face_count={len(faces)},',
                 f'.face_texture_indices=face_textures,.textures=textures,.texture_count={len(textures)},',
                 f'.palettes_rgb555=0,.palette_count=0,.palette_base=0,.luts_rgb555=luts,.lut_count={lut_count}}};']
    else:
        for i, t in enumerate(textures):
            code.append(f'{{.pixels=pixels_{i},.width={t.width},.height={t.height},.pixel_count={len(t.pixels)}}},')
        code += ['};', 'static const uint16_t palette[]={', array(palette), '};',
                 'static const uint16_t face_textures[]={', array(face_textures), '};',
                 'const sat_model_asset_t castle_model={.vertices=vertices,',
                 f'.vertex_count={len(vertices)},.indices=faces,.face_count={len(faces)},',
                 f'.face_texture_indices=face_textures,.textures=textures,.texture_count={len(textures)},',
                 '.palettes_rgb555=palette,.palette_count=1,.palette_base=2};']
    code += ['static const sm64ds_prism_t prisms[]={']
    bounds = []
    for p in prisms:
        lo = tuple(min(v[i] for v in p.vertices) for i in range(3))
        hi = tuple(max(v[i] for v in p.vertices) for i in range(3))
        bounds.append((lo, hi))
        code.append('{' + ','.join((vec(p.vertices[0]), vec(p.normal), '{' + ','.join(vec(e) for e in p.edges) + '}', vec(lo), vec(hi), str(fx(p.extent)), str(p.attribute))) + '},')
    code += ['};']
    ox = math.floor((min(b[0][0] for b in bounds) - 4) / 32) * 32
    oz = math.floor((min(b[0][2] for b in bounds) - 4) / 32) * 32
    nx = math.ceil((max(b[1][0] for b in bounds) + 4 - ox) / 32)
    nz = math.ceil((max(b[1][2] for b in bounds) + 4 - oz) / 32)
    bins = [[] for _ in range(nx * nz)]
    for i, (lo, hi) in enumerate(bounds):
        for z in range(max(0, int((lo[2] - 4 - oz) // 32)), min(nz, int((hi[2] + 4 - oz) // 32) + 1)):
            for x in range(max(0, int((lo[0] - 4 - ox) // 32)), min(nx, int((hi[0] + 4 - ox) // 32) + 1)):
                bins[z * nx + x].append(i)
    offsets = [0]
    indices = []
    for b in bins:
        indices.extend(b)
        offsets.append(len(indices))
    code += ['static const uint16_t cam_clps[]={', array(cam_clps or [0]), '};',
             'static const uint8_t cam_views[]={', array(cam_views or [0xFF]), '};',
             'static const uint32_t offsets[]={', array(offsets), '};',
             'static const uint16_t collision_indices[]={', array(indices), '};',
             'const sm64ds_collision_t castle_collision={.prisms=prisms,.offsets=offsets,.indices=collision_indices,',
             f'.count={len(prisms)},.nx={nx},.nz={nz},.origin_x={fx(ox)},.origin_z={fx(oz)},'
             f'.slippery_attrs=0x{slippery_mask:08x}u,.water_attrs=0x{water_mask:08x}u,'
             f'.cam_clps=cam_clps,.cam_clps_count={len(cam_clps)},.cam_view_types=cam_views,.cam_view_count={len(cam_views)},'
             f'.climb_enabled={int(BY_NAME[stage].climb_enabled)}}};', '']
    props_report = {}
    c1f_objs = None
    if lut4:
        if is_castle_1f:
            prop_h, prop_c, c1f_objs, props_report = _build_castle_1f_props(fs)
        elif not is_interior:
            prop_h, prop_c, props_report = _build_castle_props(fs, stage)
        else:
            prop_h, prop_c, props_report = [], [], {}
        header.extend(prop_h)
        code.extend(prop_c)
        code.append('')
    if not any(line.startswith('#define CASTLE_PAINTING_COUNT ') for line in header):
        header.append('#define CASTLE_PAINTING_COUNT 0u')
    if not any(line.startswith('#define CASTLE_TREE_COUNT ') for line in header):
        header.append('#define CASTLE_TREE_COUNT 0u')
    floor_decals = []
    if room_meta is not None:
        room_first, room_count_arr, room_vfirst, room_vcount, room_min, room_max = room_meta
        room_doors = c1f_objs.doors if c1f_objs else _stage_room_doors(level_data)
        room_portals = _compute_room_portals(
            vertices, faces, face_rooms, len(room_first), room_doors
        )
        room_adj = _compute_room_adjacency(
            room_min, room_max, room_doors, portals=room_portals
        )
        support_rooms = [face_rooms[f] for f, _ in planes] or [0]
        # Floor decal faces in room 0 (e.g. the iconic Sun Carpet floating 1 unit
        # above the sunken checkered pit floor) need a slight painter-depth bias so
        # underlying larger floor strips never sort over them.
        for fi, (face, mat) in (enumerate(zip(faces, materials)) if is_castle_1f else ()):
            if face_rooms[fi] != 0:
                continue
            tex = m.material_textures[mat]
            if tex is None or not any(px[3] == 0 for px in tex.pixels):
                continue
            ys = [vertices[vi][1] for vi in face]
            if max(ys) - min(ys) <= 0.05 and max(ys) < -0.5:
                floor_decals.append(fi)
        header += [
            f'#define STAGE_ROOM_CAP {max(1, len(room_first))}u',
        ]
        code += [
            'static const uint16_t castle_room_first[STAGE_ROOM_CAP]={', array(room_first), '};',
            'static const uint16_t castle_room_count[STAGE_ROOM_CAP]={', array(room_count_arr), '};',
            'static const uint16_t castle_room_vfirst[STAGE_ROOM_CAP]={', array(room_vfirst), '};',
            'static const uint16_t castle_room_vcount[STAGE_ROOM_CAP]={', array(room_vcount), '};',
            'static const sat_vec3_t castle_room_min[STAGE_ROOM_CAP]={',
            ',\n'.join(vec(v) for v in room_min), '};',
            'static const sat_vec3_t castle_room_max[STAGE_ROOM_CAP]={',
            ',\n'.join(vec(v) for v in room_max), '};',
            'static const sat_aabb3_t castle_room_bounds[STAGE_ROOM_CAP]={',
            ',\n'.join(aabb_literal(lo, hi) for lo, hi in zip(room_min, room_max)), '};',
            'static const uint32_t castle_room_adj[STAGE_ROOM_CAP]={', array(room_adj), '};',
            'static const uint8_t castle_support_rooms[]={', array(support_rooms), '};',
            'static const uint16_t castle_floor_decals[]={', array(floor_decals or [0]), '};',
            'static const sat_vec3_t castle_portal_pos[]={',
            ',\n'.join(vec(pos) for pos, _, _ in room_portals) if room_portals else '{0,0,0}', '};',
            'static const uint8_t castle_portal_room_a[]={',
            array([ra for _, ra, _ in room_portals] or [0]), '};',
            'static const uint8_t castle_portal_room_b[]={',
            array([rb for _, _, rb in room_portals] or [0]), '};',
            'static const stage_rooms_data_t castle_rooms={',
            f'.count={len(room_first)}u,.face_first=castle_room_first,.face_count=castle_room_count,',
            '.vertex_first=castle_room_vfirst,.vertex_count=castle_room_vcount,',
            '.bounds=castle_room_bounds,.support_segments=castle_support_rooms,',
            '.minimum=castle_room_min,.maximum=castle_room_max,',
            f'.adjacent=castle_room_adj,.portal_count={len(room_portals)}u,',
            '.portal_position=castle_portal_pos,.portal_room_a=castle_portal_room_a,',
            '.portal_room_b=castle_portal_room_b',
            '};',
            '',
        ]
        props_report['castle_room_counts'] = room_count_arr
        props_report['castle_room_vcounts'] = room_vcount
        props_report['castle_room_adj'] = room_adj
        props_report['castle_portal_count'] = len(room_portals)
    if chunk_meta is not None and room_meta is None:
        chunk_first, chunk_count_arr, chunk_vfirst, chunk_vcount, chunk_min, chunk_max = chunk_meta
        support_chunks = [face_chunks[f] for f, _ in planes] or [0]
        water_layers_asset = 'castle_chunk_layer' if water_y is not None else '0'
        header += [
            f'#define STAGE_CHUNK_CAP {max(1, len(chunk_first))}u',
        ]
        code += [
            'static const uint16_t castle_chunk_first[STAGE_CHUNK_CAP]={', array(chunk_first), '};',
            'static const uint16_t castle_chunk_count[STAGE_CHUNK_CAP]={', array(chunk_count_arr), '};',
            'static const uint16_t castle_chunk_vfirst[STAGE_CHUNK_CAP]={', array(chunk_vfirst), '};',
            'static const uint16_t castle_chunk_vcount[STAGE_CHUNK_CAP]={', array(chunk_vcount), '};',
            'static const sat_aabb3_t castle_chunk_bounds[STAGE_CHUNK_CAP]={',
            ',\n'.join(aabb_literal(lo, hi) for lo, hi in zip(chunk_min, chunk_max)), '};',
            'static const uint8_t castle_support_chunks[]={', array(support_chunks), '};',
            '',
        ]
        if water_y is not None:
            header += ['#define CASTLE_WATER_LAYERS 1']
            if water_plane_bounds:
                header += ['#define CASTLE_WATER_PLANE 1']
                # The original MC_WATER texture and its BTA scroll, emitted only
                # when this stage actually places the MC_WATER actor.
                if any(placements.get('MC_WATER') for placements in
                       [actor_placements(fs, stage, list(WATER_ACTOR_KCL), star=1)]):
                    wheader, wcode, winfo = _emit_water_texture(fs)
                    header += wheader
                    code += wcode
                    props_report['castle_water_texture'] = winfo
            code += ['/* 0 below the water surface, 1 the water, 2 above it. */',
                     'static const uint8_t castle_chunk_layer[STAGE_CHUNK_CAP]={',
                     array([water_layer(faces[f], materials[f]) for f in chunk_first]), '};', '']
            props_report['castle_chunk_layers'] = Counter(water_layer(faces[f], materials[f]) for f in chunk_first)
        code += [
            'static const stage_chunks_data_t castle_chunks={',
            f'.count={len(chunk_first)}u,.face_first=castle_chunk_first,',
            '.face_count=castle_chunk_count,.vertex_first=castle_chunk_vfirst,',
            '.vertex_count=castle_chunk_vcount,.bounds=castle_chunk_bounds,',
            f'.support_segments=castle_support_chunks,.water_layers={water_layers_asset}',
            '};',
            '',
        ]
        props_report['castle_chunk_count'] = len(chunk_first)
        props_report['castle_chunk_max_faces'] = max(chunk_count_arr) if chunk_count_arr else 0
        props_report['castle_chunk_size'] = chunk_size
    if chunk_meta is None or room_meta is not None:
        header += [
            '#define STAGE_CHUNK_CAP 1u',
        ]
        code += [
            'static const uint16_t castle_chunk_first[STAGE_CHUNK_CAP]={0};',
            'static const uint16_t castle_chunk_count[STAGE_CHUNK_CAP]={0};',
            'static const uint16_t castle_chunk_vfirst[STAGE_CHUNK_CAP]={0};',
            'static const uint16_t castle_chunk_vcount[STAGE_CHUNK_CAP]={0};',
            'static const sat_aabb3_t castle_chunk_bounds[STAGE_CHUNK_CAP]={{0}};',
            'static const uint8_t castle_support_chunks[]={0};',
            '',
        ]
    if room_meta is None:
        header.append('#define STAGE_ROOM_CAP 1u')
    floor_decals_asset = 'castle_floor_decals' if room_meta is not None else '0'
    code += [
        'static const stage_support_data_t castle_support={',
        f'.plane_count={len(planes)}u,.plane_faces=castle_support_faces,',
        '.plane_normals=castle_support_normals,',
        f'.floor_decal_count={len(floor_decals)}u,.floor_decals={floor_decals_asset}',
        '};',
        '',
    ]
    water_asset = '0'
    if water_y is not None:
        bounds = water_plane_bounds or (0, 0, 0, 0)
        code += [
            'static const stage_water_data_t castle_water={',
            f'.surface_y={fx(water_y)},.min_x={fx(bounds[0])},.max_x={fx(bounds[1])},',
            f'.min_z={fx(bounds[2])},.max_z={fx(bounds[3])},',
            f'.plane_available={int(water_plane_bounds is not None)}u',
            '};',
            '',
        ]
        water_asset = '&castle_water'
    props_report['clps_slippery_mask'] = f'0x{slippery_mask:08x}'
    actor_report = []
    actor_list = '0'
    actor_count = 0
    kinds = list(BY_NAME[stage].actors if actors is None else tuple(actors))
    for actor in ('TATEFUDA', 'KINOPIO', 'LEVEL_DOOR', 'DOKAN',
                  'PAINTING_SM_STATIC'):
        if actor not in kinds:
            spec = ACTORS[actor]
            placements = actor_placements(fs, stage,
                {actor: (spec.source or actor, spec.only_star)},
                with_param=True, with_area=True)[actor]
            if _filter_actor_params(actor, placements):
                kinds.append(actor)
    if kinds:
        actor_list = 'castle_actor_kinds'
        actor_count = len(kinds)
        placed = actor_placements(fs, stage, {k: (ACTORS[k].source or k, ACTORS[k].only_star) for k in kinds},
                                  with_param=True, with_area=True)
        # Cannons are only enterable once their buddy opens the shutter,
        # and cannon entry is not implemented yet: skip the (large) cannon
        # bake in stages whose baked buddies have no cannon role (the
        # shutter still bakes as a visual gate). Revisit with cannon entry.
        if 'CANNON' in kinds:
            buddies = placed.get('RED_BOMBHEI', [])
            if not any(len(p) > 6 and (p[6] & 0xFF) in (1, 2) for p in buddies):
                kinds.remove('CANNON')
                actor_count = len(kinds)
        # The Chain Chomp's stump is spawned by the chomp at its own
        # placement in the DS (not a level placement): bake it as extra
        # PILE placements appended after the level piles, so wanwan.c
        # finds stump i at pile index (pile.count - wanwan.count + i).
        if 'PILE' in kinds and 'WANWAN' in kinds:
            placed['PILE'] = placed['PILE'] + placed['WANWAN']
        header.append('#include "actors/actor.h"')
        for kind in kinds:
            spec = ACTORS[kind]
            placements = _filter_actor_params(kind, placed[kind])
            yaw_offset = spec.forward_offset
            actor_positions = []
            for p in placements:
                x, y, z, yaw, param, area = p[:6]
                rx = p[6] if len(p) > 6 else 0
                angle = math.radians(yaw)
                actor_positions.append((x + math.sin(angle) * yaw_offset,
                                        y + spec.lift,
                                        z + math.cos(angle) * yaw_offset,
                                        yaw, param, area, rx))
            src, rep = bake_actor(fs, kind.lower(), spec.bmd,
                                  actor_positions, scale=spec.scale,
                                  byte_budget=spec.byte_budget, max_size=spec.max_size,
                                  max_depth=spec.max_depth, one_sided=spec.one_sided, behavior=spec.behavior,
                                  speed=spec.speed, range_=spec.range_, radius=spec.radius,
                                  fuse_steps=spec.fuse_steps, blast=spec.blast, hp=spec.hp, top=spec.top,
                                  stun_steps=spec.stun_steps, unlock_by=spec.unlock_by, coin_value=spec.coin_value,
                                  star_bit=spec.star_bit, spare=spec.spare,
                                  path_data=_ironball_path_data(fs, stage, actor_positions) if kind == 'IRONBALL' else None)
            (out / f'actor_{kind.lower()}.c').write_text(src)
            actor_report.append(rep)
            header.append(f'extern sm64ds_actor_kind_t actor_kind_{kind.lower()};')
        # Scene face slots reserved for actors (~150 B each in Low WRAM); the draw drops
        # placements that no longer fit, nearest-first by list order.
        header.append(f'#define CASTLE_ACTOR_FACE_CAP {min(640, sum(r["faces"] * r["count"] for r in actor_report))}u')
        header.append('extern sm64ds_actor_kind_t *const castle_actor_kinds[];')
        code += ['sm64ds_actor_kind_t *const castle_actor_kinds[]={'] + [
            f'  &actor_kind_{k.lower()},' for k in kinds] + ['};', '']
        props_report['actor_kinds'] = actor_report
    else:
        header.append('#define CASTLE_ACTOR_FACE_CAP 0u')
    entrances, warps = _stage_warps(stage, stage_entrance, warp_target, c1f_objs, fx, spawn_yaw,
                                    spawn if stage == 'main_castle' else None,
                                    _stage_room_doors(level_data))
    desc = {'castle_1f': ('C1F', 1, (3, 4, 7), 52, 32),
            'castle_b1': ('CASTLEB1', 1, (3, 4, 7), 52, 32)}.get(stage) or (
        ('EXT', 0, (12, 20, 30), 65, 35) if stage_entrance is None else (stage_bin, 2, (12, 20, 30), 65, 35))
    kill_y = fx(min(v[1] for v in vertices) - 64.0)   # nothing below the lowest vertex to land on
    pass_doors = c1f_objs.doors if c1f_objs else _stage_room_doors(level_data)
    pass_doors = [door for door in pass_doors if not door.is_level_exit and
                  (c1f_objs is not None or
                   (level_data.area_count > 1 and door.in_area != door.out_area))]
    if pass_doors:
        code += ['const sat_vec3_t castle_pass_door_positions[]={',
                 ',\n'.join(vec(door.position) for door in pass_doors), '};',
                 'const int16_t castle_pass_door_yaw_degrees[]={',
                 array([door.yaw_deg for door in pass_doors]), '};', '']
    pass_door_positions = 'castle_pass_door_positions' if pass_doors else '0'
    pass_door_yaws = 'castle_pass_door_yaw_degrees' if pass_doors else '0'
    paintings_asset = '&castle_paintings' if props_report.get('castle_painting_count', 0) else '0'
    course_return = '&stage_warps[0]' if stage in BY_NAME and BY_NAME[stage].painting else '0'
    props_asset = '&castle_props' if 'castle_tree_count' in props_report else '0'
    intro_props_available = int(with_intro_props and not is_interior)
    rooms_asset = '&castle_rooms' if room_meta is not None else '0'
    chunks_asset = '&castle_chunks' if chunk_meta is not None and room_meta is None else '0'
    header += ['extern const stage_entrance_t stage_entrances[];', 'extern const stage_warp_t stage_warps[];',
               'extern const stage_desc_t stage_desc;']
    code += ['const stage_entrance_t stage_entrances[]={'] + [
        f'  {{{x},{z},{fc},{yaw},{facing}}},' for x, z, fc, yaw, facing in entrances] + ['};',
        'const stage_warp_t stage_warps[]={'] + [
        f'  {{{{{b[0]},{b[1]},{b[2]}}},{{{b[3]},{b[4]},{b[5]}}},"{target}",{ent}u,{air}u}},'
        for b, target, ent, air in warps] + ['};',
        f'const stage_desc_t stage_desc={{"{desc[0]}",{desc[1]}u,{{{desc[2][0]},{desc[2][1]},{desc[2][2]}}},'
        f'{desc[3]},{desc[4]},{BY_NAME[stage].far_cull if stage in BY_NAME else 0},{kill_y},'
        f'{stage_area_count}u,{len(entrances)}u,{len(warps)}u,{len(pass_doors)}u,'
        f'stage_entrances,stage_warps,{course_return},{pass_door_positions},{pass_door_yaws},'
        f'{paintings_asset},{props_asset},{intro_props_available}u,{actor_list},{actor_count}u,'
        f'{rooms_asset},{chunks_asset},&castle_support,{water_asset},'
        f'{int(not is_interior)}u' + '};', '']
    (out / 'stage_data.h').write_text('\n'.join(header) + '\n')
    (out / 'stage_data.c').write_text('\n'.join(code))

    # A level with a water surface also needs Mario's swim stroke and float.
    mario_clips = []
    if water_layers:
        mario_clips = [f'--clip={c}' for c in (
            'idle=ARCHIVE/arc0.narc:179', 'walk=ARCHIVE/arc0.narc:180',
            'run=ARCHIVE/arc0.narc:145', 'jump=ARCHIVE/arc0.narc:120',
            'swim=data/player/swim.bca', 'swim_wait=data/player/swim_wait.bca')]
    if lut4:
        convert(['--rom', str(rom), '--out', str(out), '--tile-size', '24', '--lut4', '--adaptive-size',
                 *mario_clips])
        if stage == 'main_castle':
            convert(['--rom', str(rom), '--out', str(out), '--kind', 'skybox', '--model', sky_model,
                     '--name', 'skybox_preview', '--tile-size', '16', '--lut4', '--subdivide-sky'])
    else:
        convert(['--rom', str(rom), '--out', str(out), '--tile-size', '24', *mario_clips])
        if stage == 'main_castle':
            convert(['--rom', str(rom), '--out', str(out), '--kind', 'skybox', '--model', sky_model,
                     '--name', 'skybox_preview'])
    if not is_interior:
        # The stage runtime uses this VDP2 panorama. Only main_castle also
        # exports a VDP1 preview for the standalone viewer target.
        sh, sc, sky_report = emit_sky_panorama(convert_bmd(fs.read(sky_model)), 'sky_panorama')
        (out / 'sky_panorama.h').write_text(sh)
        (out / 'sky_panorama.c').write_text(sc)
        (out / 'sky_panorama.json').write_text(json.dumps(sky_report, indent=2) + '\n')

    # The gameplay head shares the body's bone-local convention. The
    # top-level b_mario_head_cap is a different, larger model/orientation.
    head = convert_bmd(fs.read('ARCHIVE/arc0.narc:129'))
    h, c, head_report = emit_skybox(head, 'mario_head', palette_base=4, tile_size=24,
                                    lut4=lut4, adaptive_size=lut4)
    # Reuse the plain rigid-model emitter, retaining head-local coordinates.
    # The runtime attaches it to bone 15 rather than following the camera.
    if head_report['scale_divisor'] != 1:
        raise ValueError('head attachment requires its original model scale')
    (out / 'mario_head.h').write_text(h)
    (out / 'mario_head.c').write_text(c)

    if with_intro_props and not is_interior:
        lakitu = convert_bmd(fs.read('data/enemy/c_jugem/c_jugem.bmd'))
        lakitu_wait = Animation(fs.read('data/enemy/c_jugem/c_jugem_wait.bca'), len(lakitu.bones))
        lh, lc, lakitu_stats = emit_model(
            lakitu, [('wait', lakitu_wait)], 'lakitu_actor',
            textured=True, tile_size=8, texture_budget=16 * 1024, lut4=lut4, adaptive_size=False,
        )
        (out / 'lakitu_actor.h').write_text(lh)
        (out / 'lakitu_actor.c').write_text(lc)

        pipe_m = convert_bmd(fs.read('data/normal_obj/obj_dokan/obj_dokan.bmd'))
        ph, pc, pipe_stats = emit_skybox(
            pipe_m, 'warp_pipe', palette_base=5, tile_size=16, lut4=lut4, adaptive_size=lut4,
        )
        (out / 'warp_pipe.h').write_text(ph)
        (out / 'warp_pipe.c').write_text(pc)

        sdat = SdatArchive(fs.read('data/sound_data.sdat'))
        swar_open = sdat.decode_swar_waves(35)
        sfx_rate = 12000
        whoosh_pcm = resample_wave_s8(swar_open[0], sfx_rate)
        pipe_pcm = resample_wave_s8(swar_open[3], sfx_rate)
        if len(whoosh_pcm) & 1:
            whoosh_pcm += b'\x00'
        if len(pipe_pcm) & 1:
            pipe_pcm += b'\x00'
        def _s8_rows(raw):
            rows = []
            for idx in range(0, len(raw), 16):
                vals = [b - 256 if b >= 128 else b for b in raw[idx:idx + 16]]
                rows.append('    ' + ', '.join(f'{v:4d}' for v in vals) + ',')
            return '\n'.join(rows)
        (out / 'castle_intro_sfx.h').write_text('\n'.join([
            '#pragma once',
            '#include <stdint.h>',
            f'#define CASTLE_INTRO_SFX_RATE {sfx_rate}u',
            f'#define CASTLE_INTRO_WHOOSH_SAMPLES {len(whoosh_pcm)}u',
            f'#define CASTLE_INTRO_PIPE_SAMPLES {len(pipe_pcm)}u',
            'extern const int8_t castle_intro_whoosh_pcm[CASTLE_INTRO_WHOOSH_SAMPLES];',
            'extern const int8_t castle_intro_pipe_pcm[CASTLE_INTRO_PIPE_SAMPLES];',
            '',
        ]))
        (out / 'castle_intro_sfx.c').write_text('\n'.join([
            '#include "castle_intro_sfx.h"',
            '/* Locally generated from a user-provided ROM; not for public distribution. */',
            'const int8_t castle_intro_whoosh_pcm[CASTLE_INTRO_WHOOSH_SAMPLES] = {',
            _s8_rows(whoosh_pcm),
            '};',
            'const int8_t castle_intro_pipe_pcm[CASTLE_INTRO_PIPE_SAMPLES] = {',
            _s8_rows(pipe_pcm),
            '};',
            '',
        ]))
        props_report['intro_props'] = {
            'lakitu_tex_bytes': lakitu_stats['texture_pixels_bytes'],
            'pipe_tex_bytes': pipe_stats['texture_pixels_bytes'],
            'pipe_scale_divisor': pipe_stats['scale_divisor'],
            'sfx_bytes': len(whoosh_pcm) + len(pipe_pcm),
        }
    report = {'rom_sha256': fs.sha256, 'stage': stage, 'render_vertices': len(vertices), 'render_faces': len(faces),
              'render_quads': sum(1 for f in faces if f[2] != f[3]),
              'render_triangles': sum(1 for f in faces if f[2] == f[3]),
              'merged_quad_pairs': merged_quad_count,
              'vertex_colors': vertex_colors,
              'lut4': lut4,
              'castle_lut_count': lut_count,
              'castle_tile_sizes': tile_size_hist,
              'split_edge': split_edge, 'sdk_split_grid': sdk_split, 'split_radius': split_radius,
              'max_edge': max_edge, 'max_edge_radius': max_edge_radius,
              'water_layers_y': water_y, 'water_faces_cut': water_cut,
              'refine_faces': list(refine_faces), 'refine_grid': refine_grid,
              'refine_grid_overrides': refine_grids,
              'refine_axes_overrides': refine_axes, 'pack_split_quads': pack_split_quads,
              'source_render_faces': len(m.faces),
              'flat_render_faces': len(flat_faces),
              'support_plane_faces': len(planes),
              'castle_tile_size': tile_size, 'actor_tile_size': 24,
              'castle_high_resolution_faces': len(high_faces),
              'castle_texture_samples': texture_samples,
              'stitched_source_faces': list(stitch_sources),
              'stitched_cross_source_pairs': [list(pair) for pair in stitch_cross_sources],
              'castle_high_resolution_face_ids': high_faces,
              'castle_texture_bytes': pixels, 'castle_texture_tiles': len(textures), 'kcl_prisms': len(prisms),
              'collision_grid': [nx, nz], 'collision_grid_references': len(indices),
              'world_units_per_bmd_unit': 64, 'world_units_per_ds_unit': 0.064,
              'head_attachment_bone': 15, 'head_texture_bytes': head_report['texture_pixels_bytes'],
              'head_model': 'ARCHIVE/arc0.narc:129',
              'render_lod': 'full detail with experimental face split' if split_edge or sdk_split else
                            'original full-detail mesh; no visual HLOD switching',
              'physics': 'prototype KCL locomotion; CLPS attributes retained but behaviors not implemented',
              **props_report}
    (out / 'castle_scene.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--rom', type=Path, required=True)
    p.add_argument('--out', type=Path, default=Path('private/castle'))
    p.add_argument('--tile-size', type=int, choices=(8, 16), default=16)
    p.add_argument('--split-edge', type=float, default=0, help='Experimental one-pass static face split threshold in world units')
    p.add_argument('--sdk-split-grid', type=float, default=0, help='Experimental LibSaturn XZ grid split size')
    p.add_argument('--split-radius', type=float, default=96, help='XZ radius around spawn for SDK split')
    p.add_argument('--max-edge', type=float, default=0, help='Subdivide oversized faces exceeding this edge length in world units')
    p.add_argument('--water-layers', action='store_true', help='Chunk the level into below/water/above layers of the main water surface, drawn far side first (needs --chunk-size)')
    p.add_argument('--water-y', type=float, help='Explicit visual water height in Saturn world units')
    p.add_argument('--water-region', type=float, nargs=4, metavar=('X0', 'X1', 'Z0', 'Z1'),
                   help='Explicit rectangular visual water region (requires --water-y)')
    p.add_argument('--max-edge-radius', type=float, default=0, help='Optional XZ radius around spawn for --max-edge (0 = whole castle)')
    p.add_argument('--refine-face', type=int, action='append', default=[], help='Source face ID to split on the finer grid; repeatable')
    p.add_argument('--refine-manifest', type=Path, help='Validated source faces to refine')
    p.add_argument('--refine-grid', type=float, default=0, help='Fine grid size for selected source faces')
    p.add_argument('--pack-split-quads', action='store_true', help='Keep convex split pieces as native quads where possible')
    p.add_argument('--merge-quads', action='store_true', help='Merge coplanar UV/color-consistent triangle pairs into native VDP1 quads')
    p.add_argument('--vertex-colors', action='store_true', help='Modulate baked face textures with DS BMD vertex colors')
    p.add_argument('--lut4', action='store_true', help='Emit 4-bit VDP1 LUT4 textures with adaptive non-square sizes and per-group LUTs')
    p.add_argument('--max-tile-size', type=int, default=48, choices=(16, 24, 32, 48, 64), help='Maximum axis size for adaptive LUT4 castle tiles')
    p.add_argument('--libsaturn-source', type=Path, help='LibSaturn source checkout for SDK splitting')
    p.add_argument('--adaptive-faces', type=int, default=0, help='Maximum faces with 16x16 adaptive bakes')
    p.add_argument('--adaptive-priorities', type=Path, help='JSON source-face weights or a list of per-render-face weights')
    p.add_argument('--stitch-source', type=int, action='append', default=[], help='Experimentally stitch baked edges of this original source face')
    p.add_argument('--stitch-cross-source', type=int, nargs=2, action='append', default=[], metavar=('FACE_A', 'FACE_B'), help='Experimentally stitch shared edges between two source faces')
    p.add_argument('--texture-budget', type=int, default=96 * 1024, help='Adaptive castle pixel budget in bytes')
    p.add_argument('--texture-samples', type=int, choices=(1, 2, 4), default=1, help='Samples per axis for filtered castle bakes')
    p.add_argument('--stage', choices=SUPPORTED_STAGES,
                   default='main_castle', help='Castle stage to export')
    p.add_argument('--chunk-size', type=float, default=0, help='Partition exterior world into XZ spatial chunks of this size for frustum culling')
    p.add_argument('--spawn', nargs=3, type=float, default=None, metavar=('X', 'Z', 'Y'),
                   help='Override the course spawn in Saturn units (X, Z, floor Y)')
    p.add_argument('--spawn-yaw', type=int, default=None,
                   help='Override the course spawn/camera yaw (degrees)')
    p.add_argument('--actors', nargs='*', default=None, help='Override the stage table actor kinds')
    p.add_argument('--warp-target', default='', help='Override target binary name for stage warp (e.g. EXT.BIN)')
    p.add_argument('--with-intro-props', action='store_true', help='Also emit Lakitu, green warp pipe, and opening SFX for Act III cutscene')
    a = p.parse_args()
    prepare(a.rom, a.out, a.tile_size, a.split_edge, a.sdk_split_grid,
            a.libsaturn_source, a.split_radius, a.adaptive_faces, a.texture_budget, a.texture_samples,
            a.refine_face, a.refine_grid, a.refine_manifest, a.adaptive_priorities, a.stitch_source, a.stitch_cross_source,
            a.pack_split_quads, a.vertex_colors, a.merge_quads, a.lut4, a.max_edge, a.max_edge_radius, a.max_tile_size,
            a.stage, a.chunk_size, a.warp_target, a.with_intro_props, a.actors, a.spawn,
            a.water_layers, a.spawn_yaw, a.water_y, a.water_region)
