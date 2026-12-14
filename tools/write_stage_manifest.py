#!/usr/bin/env python3
"""Write CMake's enabled stage lists from the shared stage table."""
import argparse
import re
from pathlib import Path

from stage_table import STAGES


def stage_capabilities(stage_dir):
    """Read generated capacity and optional asset capabilities once at manifest time."""
    header = stage_dir / 'stage_data.h'
    if not header.exists():
        return {'chunks': False, 'water_layers': False, 'water_plane': False}
    text = header.read_text()

    def define(name):
        match = re.search(rf'^#define {name} (.+?)\s*$', text, re.MULTILINE)
        return match.group(1) if match else None

    chunk_cap = define('STAGE_CHUNK_CAP')
    chunk_count = int(chunk_cap.rstrip('uU')) if chunk_cap else 1
    return {
        'chunks': chunk_count > 1,
        'water_layers': define('CASTLE_WATER_LAYERS') == '1',
        'water_plane': define('CASTLE_WATER_PLANE') == '1',
    }


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--generated-root', type=Path, default=Path('private'))
    args = parser.parse_args()

    stages = [stage for stage in STAGES
              if stage.enabled and stage.name != 'main_castle']
    if any(not stage.build_dir or not stage.build_target for stage in stages):
        raise SystemExit('enabled stages need build_dir and build_target')
    capabilities = [stage_capabilities(args.generated_root / stage.build_dir)
                    for stage in stages]
    rows = {
        'SM64DS_ENABLED_STAGE_NAMES': [stage.name for stage in stages],
        'SM64DS_ENABLED_STAGE_TARGETS': [stage.build_target for stage in stages],
        'SM64DS_ENABLED_STAGE_BINS': [f'{stage.bin}.BIN' for stage in stages],
        'SM64DS_ENABLED_STAGE_DIRS': [f'private/{stage.build_dir}' for stage in stages],
        'SM64DS_ENABLED_STAGE_CAMERA_LOW': ['ON' if stage.camera_low else 'OFF'
                                            for stage in stages],
        'SM64DS_ENABLED_STAGE_CHUNKED': ['ON' if item['chunks'] else 'OFF'
                                          for item in capabilities],
        'SM64DS_ENABLED_STAGE_WATER_LAYERS': ['ON' if item['water_layers'] else 'OFF'
                                              for item in capabilities],
        'SM64DS_ENABLED_STAGE_WATER_PLANE': ['ON' if item['water_plane'] else 'OFF'
                                             for item in capabilities],
        'SM64DS_ENABLED_STAGE_MUSIC': [stage.music or 'off' for stage in stages],
    }
    lines = ['# Generated from tools/stage_table.py; do not edit.']
    for variable, values in rows.items():
        lines.append(f'set({variable}')
        lines.extend(f'  "{value}"' for value in values)
        lines.append(')')
    main_castle = next(stage for stage in STAGES if stage.name == 'main_castle')
    castle = stage_capabilities(args.generated_root / main_castle.build_dir)
    lines.append(f'set(SM64DS_CASTLE_CHUNKED {"ON" if castle["chunks"] else "OFF"})')
    lines.append(f'set(SM64DS_CASTLE_WATER_LAYERS {"ON" if castle["water_layers"] else "OFF"})')
    lines.append(f'set(SM64DS_CASTLE_WATER_PLANE {"ON" if castle["water_plane"] else "OFF"})')
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
