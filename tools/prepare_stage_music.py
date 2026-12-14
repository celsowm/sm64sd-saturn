#!/usr/bin/env python3
"""Pack stage music (native note scores + PCM8 banks) into MUSIC.BIN.

Each unique track is converted with tools/convert_note_seq.collect_track:
referenced SWAR waves become a PCM8 bank and the sequence's loop section
becomes score records (16 bytes, big-endian: u32 tick, u16 sample, u16 gate,
u16 volume, i16 pan, u32 pitch). MUSIC.BIN concatenates every track's bank
then its score; stage_music_meta.h carries absolute offsets, the combined
sample table, the per-track table, and STAGE_MUSIC_KEY_* macros mapping
stage music keys (tools/stage_table.py `music` field) to track indices.
An oracle WAV per track (the offline renderer) supports capture checks.

Runtime buffer limits the packer enforces: <= 3072 score events and
<= 32768 samples per wave (runtime/stage/stage_music.c caps).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.convert_note_seq import collect_track, render_loop_oracle
from tools.sm64ds_pipeline.filesystem import Filesystem
from tools.sm64ds_pipeline.sdat import SdatArchive

# Unique tracks in MUSIC.BIN order: (track key, DS sequence).
TRACKS = [
    ("grounds", "NCS_BGM_CHIJOU"),
    ("shiro", "NCS_BGM_SHIRO"),
    ("bomb", "NCS_BGM_BOMB"),
    ("athletic", "NCS_BGM_ATHRETIC"),
    ("dungeon", "NCS_BGM_DUNGEON"),
    ("water", "NCS_BGM_WATER"),
    ("snow", "NCS_BGM_SNOW2"),
    ("boss", "NCS_BGM_BOSS"),
]

# Stage music keys (stage_table.py `music` field) -> unique track key.
# Assignments are provisional where the DS course->BGM table was not
# consulted; verify by audition against the oracle WAVs.
KEYS = {
    "castle_grounds": "grounds",
    "castle_1f": "shiro",
    "castle_b1": "dungeon",
    "main_garden": "grounds",
    "bombhei_map": "bomb",
    "bombhei_boss": "boss",
    "battan_king_map": "athletic",
    "snow_mt": "snow",
}

SCORE_RECORD = struct.Struct(">IHHHhI")  # tick, sample, gate, volume, pan, pitch
assert SCORE_RECORD.size == 16

MAX_EVENTS = 3072
MAX_SAMPLE_BYTES = 32768


def prepare(rom: Path, out: Path, *, rate: int = 22050,
            max_seconds: float = 300.0, scale: float = 1.1) -> dict:
    fs = Filesystem.from_file(rom)
    sdat = SdatArchive(fs.read("data/sound_data.sdat"))

    blob = bytearray()
    sample_entries: list[dict] = []   # all tracks concatenated
    track_entries: list[dict] = []
    track_reports: list[dict] = []
    for track_key, seq_name in TRACKS:
        track = collect_track(sdat, seq_name, rate=rate,
                              max_seconds=max_seconds, scale=scale)
        if len(track["score"]) > MAX_EVENTS:
            raise ValueError(f"{seq_name}: {len(track['score'])} events exceeds "
                             f"runtime cap {MAX_EVENTS}")
        first_sample = len(sample_entries)
        for row in track["bank_rows"]:
            if row["samples"] > MAX_SAMPLE_BYTES:
                raise ValueError(f"{seq_name}: sample of {row['samples']} bytes "
                                 f"exceeds runtime scratch {MAX_SAMPLE_BYTES}")
            sample_entries.append({
                "offset": len(blob),
                "samples": row["samples"],
                "loop_start": row["loop_start"],
                "loop_end": row["loop_end"],
                "loop": 1 if row["loop"] else 0,
            })
            blob += row["pcm8"]
        score_offset = len(blob)
        for event in track["score"]:
            blob += SCORE_RECORD.pack(
                event["tick"], event["sample"], event["gate"],
                event["volume"], event["pan"], event["pitch"])
        track_entries.append({
            "key": track_key,
            "sample_first": first_sample,
            "sample_count": len(track["bank_rows"]),
            "score_offset": score_offset,
            "score_bytes": len(track["score"]) * SCORE_RECORD.size,
            "length_ticks": track["loop_ticks"],
        })
        track_reports.append({
            "key": track_key,
            "sequence": seq_name,
            "loop_start_sec": round(track["loop_start_sec"], 3),
            "loop_end_sec": round(track["loop_end_sec"], 3),
            "loop_ticks": track["loop_ticks"],
            "notes_emitted": len(track["score"]),
            "score_bytes": len(track["score"]) * SCORE_RECORD.size,
            "notes_skipped_pitch": track["notes_skipped_pitch"],
            "max_polyphony_gate": track["max_polyphony_gate"],
            "bank_pcm8_bytes": 0,  # filled below once offsets are final
            "max_sample_bytes": max((r["samples"] for r in track["bank_rows"]),
                                    default=0),
            "samples": [
                {k: v for k, v in row.items() if k != "pcm8"}
                for row in track["bank_rows"]
            ],
        })
        oracle = render_loop_oracle(sdat, seq_name, rate,
                                    track["loop_start_sec"],
                                    track["loop_end_sec"])
        out.mkdir(parents=True, exist_ok=True)
        with wave.open(str(out / f"oracle_{track_key}.wav"), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(rate)
            le = bytearray(len(oracle))
            le[0::2] = oracle[1::2]
            le[1::2] = oracle[0::2]
            w.writeframes(bytes(le))

    # Fill each track's bank byte count once offsets are final.
    for i, entry in enumerate(track_entries):
        bank_start = sample_entries[entry["sample_first"]]["offset"] \
            if entry["sample_count"] else entry["score_offset"]
        track_reports[i]["bank_pcm8_bytes"] = entry["score_offset"] - bank_start

    (out / "MUSIC.BIN").write_bytes(bytes(blob))

    track_index = {entry["key"]: i for i, entry in enumerate(track_entries)}
    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "",
        "/* Generated by tools/prepare_stage_music.py from a user-provided ROM. */",
        "",
        f"#define STAGE_MUSIC_FILE_BYTES {len(blob)}u",
        f"#define STAGE_MUSIC_SAMPLE_RATE {rate}u",
        f"#define STAGE_MUSIC_TRACK_COUNT {len(track_entries)}u",
        "",
        "typedef struct {",
        "    uint32_t offset;      /* absolute offset in MUSIC.BIN */",
        "    uint32_t samples;",
        "    uint16_t loop_start;",
        "    uint16_t loop_end;",
        "    uint8_t loop;",
        "    uint8_t reserved;",
        "} stage_music_sample_t;",
        "",
        f"#define STAGE_MUSIC_SAMPLE_TOTAL {len(sample_entries)}u",
        "static const stage_music_sample_t stage_music_samples[] = {",
    ]
    for entry in sample_entries:
        lines.append(
            f"    {{{entry['offset']}u, {entry['samples']}u, "
            f"{entry['loop_start']}u, {entry['loop_end']}u, {entry['loop']}u, 0u}},")
    lines.append("};")
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    uint16_t sample_first;")
    lines.append("    uint16_t sample_count;")
    lines.append("    uint32_t score_offset;")
    lines.append("    uint32_t score_bytes;")
    lines.append("    uint32_t length_ticks;")
    lines.append("} stage_music_track_t;")
    lines.append("")
    lines.append("static const stage_music_track_t stage_music_tracks[] = {")
    for entry in track_entries:
        lines.append(
            f"    {{{entry['sample_first']}u, {entry['sample_count']}u, "
            f"{entry['score_offset']}u, {entry['score_bytes']}u, "
            f"{entry['length_ticks']}u}},")
    lines.append("};")
    lines.append("")
    for entry in track_entries:
        lines.append(
            f"#define STAGE_MUSIC_KEY_{entry['key'].upper()} "
            f"{track_index[entry['key']]}u")
    for stage_key, track_key in KEYS.items():
        lines.append(
            f"#define STAGE_MUSIC_KEY_{stage_key.upper()} "
            f"{track_index[track_key]}u")
    lines.append("")
    (out / "stage_music_meta.h").write_text("\n".join(lines), encoding="ascii")

    report = {
        "tracks": track_reports,
        "keys": KEYS,
        "file_bytes": len(blob),
        "file_sha256": hashlib.sha256(bytes(blob)).hexdigest(),
        "sample_rate": rate,
        "scale": scale,
    }
    (out / "report.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="ascii")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--rate", type=int, default=22050)
    parser.add_argument("--max-seconds", type=float, default=300.0)
    parser.add_argument("--scale", type=float, default=1.1)
    args = parser.parse_args()
    report = prepare(args.rom, args.out, rate=args.rate,
                     max_seconds=args.max_seconds, scale=args.scale)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
