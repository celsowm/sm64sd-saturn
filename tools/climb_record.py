#!/usr/bin/env python3
"""Closed-loop route recorder for a climb, driven by the probe.

    climb_record.py --pad OUT.pad [--segment 8] [--start-field 170]

Each round runs the probe with the pad committed so far and reads Mario's
actual state at the end of it. The state is the start of a new search
(tools/climb_reach.py), and the first --segment moves of that route are
appended to the pad. The probe is deterministic, so replaying the whole pad
reproduces every committed move, and a divergence from the search prediction
is corrected at the next round instead of carried forward.

Stops when Mario is within the target radius, or fails if he is reset (fell or
died) or the search cannot reach the target from the actual state.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from check_castle_capture import check  # noqa: E402
from climb_route_to_pad import PAD  # noqa: E402

PROBE = ROOT.parent / 'lib-saturn/harness/build-macos/probe'
BIOS = ROOT.parent / 'lib-saturn/bios/firmware/mpr-17933.bin'
NM = ROOT.parent / 'saturn-tools/bin/sh2eb-elf-nm'
ELF = ROOT / 'build/castle/sm64ds_bob.elf'
WORK = ROOT / 'private/climb-record'
TARGET = (150.0, 268.0, -345.0)   # the summit ledge, as in the search route
TARGET_RADIUS = 16.0              # XZ, units
TARGET_HEIGHT = 8.0               # Y, units
FRAMES_PER_MOVE = 50              # fields per search move (climb_reach STEPS)
WAIT_FIELDS = 10                  # fields to wait when Mario is airborne
MAX_WAITS = 30
STALL_ROUNDS = 3                  # rounds with no movement before giving up


def probe(entries, field, tag):
    """Run the probe to `field` with the pad `entries` and return Mario's state."""
    WORK.mkdir(parents=True, exist_ok=True)
    pad = WORK / 'probe.pad'
    pad.write_text('\n'.join(['# probe pad, written by tools/climb_record.py']
                             + [f'{f} {b}' for f, b in entries]) + '\n')
    wram = WORK / f'{tag}.bin'
    wram.unlink(missing_ok=True)   # a failed probe must not leave a stale dump behind
    subprocess.run([str(PROBE), '--iso', str(ROOT / 'build/castle/disc/sm64ds_bob.cue'),
                    '--bin', str(ROOT / 'build/castle/sm64ds_bob.app.bin'),
                    '--bios', str(BIOS), '--boot-mode', 'injection', '--frames', str(field),
                    '--pad-script', str(pad), '--out', str(WORK / f'{tag}.json'),
                    '--dump-wram-high', str(wram)], capture_output=True, check=False)
    if not wram.exists():
        raise RuntimeError(f'probe produced no dump at field {field}')
    return check(ELF, wram, NM, 'boot')


def feet(state):
    return state['x_units'], state['y_units'], state['z_units']


def at_target(state):
    x, y, z = feet(state)
    dist = ((x - TARGET[0]) ** 2 + (z - TARGET[2]) ** 2) ** 0.5
    return dist <= TARGET_RADIUS and abs(y - TARGET[1]) <= TARGET_HEIGHT


def search(state):
    """Route from the actual state: (reached, [(dir, jump)], highest floor text)."""
    x, y, z = feet(state)
    out = subprocess.run([sys.executable, str(ROOT / 'tools/climb_reach.py'),
                          '--spawn', f'{x:.3f}', f'{y:.3f}', f'{z:.3f}',
                          '--target', *(str(v) for v in TARGET),
                          '--keep', str(WORK / 'reach')],
                         capture_output=True, text=True, check=True).stdout
    moves = [(int(d), int(j)) for d, j in re.findall(r'^move dir=(-?\d+) jump=(\d)', out, re.M)]
    moves = [(d, j) for d, j in moves if d >= 0]
    floor = re.search(r'^highest floor (\S+)', out, re.M)
    return 'target reached' in out, moves, floor.group(1) if floor else '?'


def write_pad(path, entries, field):
    path.write_text('\n'.join(['# Recorded by tools/climb_record.py (closed loop)',
                               f'# {len(entries)} lines, ends at field {field}']
                              + [f'{f} {b}' for f, b in entries] + [f'{field} NONE']) + '\n')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--pad', type=Path, required=True, help='where the recorded pad goes')
    ap.add_argument('--segment', type=int, default=8, help='moves committed per round')
    ap.add_argument('--start-field', type=int, default=170, help='field of the first move')
    ap.add_argument('--max-rounds', type=int, default=40)
    a = ap.parse_args(argv)

    entries = [(0, 'NONE')]
    field = a.start_field
    base_resets = None
    last_feet = None
    stalled = 0
    for rnd in range(a.max_rounds):
        waits = 0
        while True:
            st = probe(entries, field, f'r{rnd}')
            if base_resets is None:
                base_resets = st['resets']
            if st['resets'] > base_resets:
                write_pad(a.pad, entries, field)
                print(f'FAILED: Mario was reset at field {field}; pad kept at {a.pad}')
                return 1
            if at_target(st):
                write_pad(a.pad, entries, field)
                x, y, z = feet(st)
                print(f'DONE: summit reached at field {field}: ({x:.1f}, {y:.1f}, {z:.1f})')
                return 0
            if st['grounded'] == 1 and not st['climbing']:
                break
            if waits >= MAX_WAITS:
                write_pad(a.pad, entries, field)
                print(f'FAILED: Mario never settled grounded (field {field})')
                return 1
            entries.append((field, 'NONE'))
            field += WAIT_FIELDS
            waits += 1

        x, y, z = feet(st)
        if last_feet is not None and max(abs(a - b) for a, b in zip((x, y, z), last_feet)) < 2.0:
            stalled += 1
            if stalled >= STALL_ROUNDS:
                write_pad(a.pad, entries, field)
                print(f'FAILED: Mario has not moved for {STALL_ROUNDS} rounds at ({x:.1f}, {y:.1f}, {z:.1f}); '
                      f'the search and the game disagree here. Pad kept at {a.pad}')
                return 1
        else:
            stalled = 0
        last_feet = (x, y, z)
        reached, moves, floor = search(st)
        print(f'round {rnd}: field {field} feet ({x:.2f}, {y:.2f}, {z:.2f}) '
              f'search: {"target" if reached else "no target"} in {len(moves)} moves, '
              f'highest floor {floor}', flush=True)
        if not moves:
            write_pad(a.pad, entries, field)
            print('FAILED: search found no route from the actual state')
            return 1
        committed = moves[:a.segment]
        for i, (d, jump) in enumerate(committed):
            f = field + FRAMES_PER_MOVE * i
            if jump:   # A for one field only: a held A would re-jump on each landing
                entries.append((f, PAD[d] + '+A'))
                entries.append((f + 1, PAD[d]))
            else:
                entries.append((f, PAD[d]))
        field += FRAMES_PER_MOVE * len(committed)
        write_pad(a.pad, entries, field)
    print(f'FAILED: {a.max_rounds} rounds without reaching the summit; pad kept at {a.pad}')
    return 1


if __name__ == '__main__':
    sys.exit(main())
