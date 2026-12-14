#!/usr/bin/env python3
"""Search a stage's collision for a walking/jumping route with the native player.

    climb_reach.py --rom ROM --stage bombhei_map \
        --spawn -398 109 406 --target 150 268 -345

Generates the stage's collision exactly as prepare_castle.py does (the same
prisms, 32-unit grid, slippery and water masks), compiles tools/climb_reach.c
against runtime/player/play.c and runs the breadth-first search. The search
drives the real sm64ds_player_step, so slopes, walls, step height and jumps
are the native rules, not a model.

Moving platforms and other dynamic objects are not in the KCL, so a target
that is reached here is reachable on static collision alone. A target that is
not reached is blocked by something this search cannot model.
"""
import argparse
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from sm64ds_pipeline.filesystem import Filesystem
from sm64ds_pipeline.kcl import decode_kcl
from sm64ds_pipeline.level import stage_overlay
from sm64ds_pipeline.level_objects import extract_clps_masks

CELL = 8  # world units per search cell


def fx(value):
    result = round(value * 65536)
    if not -2**31 <= result < 2**31:
        raise ValueError('fixed-point overflow')
    return result


def vec(value):
    return '{' + ','.join(str(fx(v)) for v in value) + '}'


def collision_inc(prisms, slippery, water, climb_enabled=False):
    """C source: prisms, the 32-unit grid and the search grid, as in prepare_castle."""
    code = ['static const sm64ds_prism_t prisms[]={']
    bounds = []
    for p in prisms:
        lo = tuple(min(v[i] for v in p.vertices) for i in range(3))
        hi = tuple(max(v[i] for v in p.vertices) for i in range(3))
        bounds.append((lo, hi))
        code.append('{' + ','.join((vec(p.vertices[0]), vec(p.normal),
                                    '{' + ','.join(vec(e) for e in p.edges) + '}',
                                    vec(lo), vec(hi), str(fx(p.extent)), str(p.attribute))) + '},')
    code.append('};')
    ox = math.floor((min(b[0][0] for b in bounds) - 4) / 32) * 32
    oz = math.floor((min(b[0][2] for b in bounds) - 4) / 32) * 32
    nx = math.ceil((max(b[1][0] for b in bounds) + 4 - ox) / 32)
    nz = math.ceil((max(b[1][2] for b in bounds) + 4 - oz) / 32)
    bins = [[] for _ in range(nx * nz)]
    for i, (lo, hi) in enumerate(bounds):
        for z in range(max(0, int((lo[2] - 4 - oz) // 32)), min(nz, int((hi[2] + 4 - oz) // 32) + 1)):
            for x in range(max(0, int((lo[0] - 4 - ox) // 32)), min(nx, int((hi[0] + 4 - ox) // 32) + 1)):
                bins[z * nx + x].append(i)
    offsets, indices = [0], []
    for b in bins:
        indices.extend(b)
        offsets.append(len(indices))
    code += ['static const uint32_t offsets[]={' + ','.join(map(str, offsets)) + '};',
             'static const uint16_t collision_indices[]={' + ','.join(map(str, indices)) + '};',
             'const sm64ds_collision_t reach_collision={.prisms=prisms,.offsets=offsets,'
             '.indices=collision_indices,'
             f'.count={len(prisms)},.nx={nx},.nz={nz},.origin_x={fx(ox)},.origin_z={fx(oz)},'
             f'.slippery_attrs=0x{slippery:08x}u,.water_attrs=0x{water:08x}u,'
             f'.climb_enabled={int(climb_enabled)}}};']
    # Search grid: 8-unit cells over the same bounds.
    sx0 = math.floor((min(b[0][0] for b in bounds) - 16) / CELL) * CELL
    sz0 = math.floor((min(b[0][2] for b in bounds) - 16) / CELL) * CELL
    snx = math.ceil((max(b[1][0] for b in bounds) + 16 - sx0) / CELL)
    snz = math.ceil((max(b[1][2] for b in bounds) + 16 - sz0) / CELL)
    code += [f'#define REACH_OX {fx(sx0)}', f'#define REACH_OZ {fx(sz0)}',
             f'#define REACH_NX {snx}', f'#define REACH_NZ {snz}']
    return '\n'.join(code) + '\n'


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--rom', default=str(ROOT / 'private/sm64ds_usa.nds'))
    ap.add_argument('--stage', default='bombhei_map')
    ap.add_argument('--spawn', nargs=3, type=float, required=True, metavar=('X', 'Y', 'Z'))
    ap.add_argument('--target', nargs=3, type=float, required=True, metavar=('X', 'Y', 'Z'))
    ap.add_argument('--keep', default='', help='directory to keep the generated source in')
    a = ap.parse_args(argv)

    fs = Filesystem(open(a.rom, 'rb').read())
    prisms = decode_kcl(fs.read(f'data/stage/{a.stage}/{a.stage}.kcl'))
    slippery, water = extract_clps_masks(fs, stage_overlay(fs, a.stage))
    from stage_table import BY_NAME
    inc = collision_inc(prisms, slippery, water, BY_NAME[a.stage].climb_enabled)

    work = Path(a.keep) if a.keep else Path(tempfile.mkdtemp(prefix='climb_reach_'))
    work.mkdir(parents=True, exist_ok=True)
    (work / 'saturn').mkdir(exist_ok=True)
    # Same minimal math3d shim the host play test uses.
    (work / 'saturn/math3d.h').write_text(
        '#pragma once\n#include <stdint.h>\n'
        'typedef struct {int32_t x,y,z;} sat_vec3_t;\n'
        'typedef struct {int32_t m[16];} sat_mat4_t;\n')
    (work / 'reach_kcl.inc').write_text(inc)
    exe = work / 'climb_reach'
    cc = shutil.which('cc') or 'cc'
    subprocess.run([cc, '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2', '-I', str(work),
                    '-I', str(ROOT / 'runtime'), str(ROOT / 'runtime/player/play.c'),
                    str(ROOT / 'runtime/world/collision.c'),
                    str(ROOT / 'runtime/player/swim.c'),
                    str(ROOT / 'runtime/player/climb.c'),
                    str(ROOT / 'tools/climb_reach.c'), '-lm', '-o', str(exe)],
                   check=True, capture_output=True, text=True)
    out = subprocess.run([str(exe)] + [str(v) for v in a.spawn + a.target],
                         check=True, capture_output=True, text=True)
    sys.stdout.write(out.stdout)
    return 0


if __name__ == '__main__':
    sys.exit(main())
