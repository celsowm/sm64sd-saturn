#!/usr/bin/env python3
"""Pack gameplay SFX into SFX.BIN + stage_sfx_meta.h for stage_audio.

Sound table below is provisional: clips were chosen by duration/spectral
heuristics over the candidate SWARs (see audition/INDEX.txt, generated
alongside) because the DS sound IDs are not decoded in this repo. Re-map
by editing SOUNDS and re-running; known anchors: WAR35#3 = pipe (used by
the castle intro), WAR9#0/#3 = star/start blips (used by the intro),
WAR37#0 = Mario "hello" (intro). Everything else is a best guess.

Budget: total PCM8 must stay under BUDGET_BYTES of SCSP Sound RAM
(512 KiB total minus driver and the music bank); the packer fails over it.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
import wave
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.sm64ds_pipeline.filesystem import Filesystem
from tools.sm64ds_pipeline.sdat import SdatArchive, resample_wave_s16

RATE_CAP = 22050
BUDGET_BYTES = 256 * 1024

# (enum name, SWAR index, wave index) in runtime ID order.
SOUNDS = [
    ("JUMP", 37, 9),
    ("LAND", 36, 2),
    ("COIN", 36, 15),
    ("HURT", 37, 12),
    ("DEATH", 37, 3),
    ("SPLASH", 36, 0),
    ("STROKE", 36, 9),
    ("STOMP", 7, 4),
    ("STAR", 9, 0),
    ("WARP", 35, 3),
    ("PAUSE_OPEN", 9, 3),
    ("PAUSE_CURSOR", 36, 14),
    ("PAUSE_CLOSE", 9, 3),
]

AUDITION_WARS = (3, 6, 7, 8, 9, 35, 36, 37)


def _wave_stats(samples: array, rate: int) -> dict:
    n = len(samples)
    if n == 0:
        return {"duration_s": 0.0, "rms": 0, "peak": 0, "zcr": 0.0}
    rms = math.sqrt(sum(int(v) * int(v) for v in samples) / n)
    peak = max(abs(int(v)) for v in samples)
    zc = sum(1 for i in range(1, n) if (samples[i - 1] < 0) != (samples[i] < 0))
    return {
        "duration_s": round(n / rate, 2),
        "rms": int(rms),
        "peak": peak,
        "zcr": round(zc / n, 3),
    }


def _write_wav(path: Path, samples: array, rate: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        le = bytearray(len(samples) * 2)
        raw = struct.pack(f"<{len(samples)}h", *samples) if samples else b""
        w.writeframes(raw)


def prepare(rom: Path, out: Path) -> dict:
    fs = Filesystem.from_file(rom)
    sdat = SdatArchive(fs.read("data/sound_data.sdat"))

    cache: dict[int, list] = {}

    def waves(war_id: int):
        if war_id not in cache:
            cache[war_id] = sdat.decode_swar_waves(war_id)
        return cache[war_id]

    # Audition sheet for every candidate wave (private, git-ignored).
    audition = out / "audition"
    index_lines = ["# war wave rate dur_s rms peak zcr chosen_as"]
    chosen = {(war, idx): name for name, war, idx in SOUNDS}
    for war_id in AUDITION_WARS:
        for idx, wv in enumerate(waves(war_id)):
            name = chosen.get((war_id, idx), "")
            _write_wav(audition / f"war{war_id}_{idx:02d}.wav",
                       wv.samples, wv.sample_rate)
            st = _wave_stats(wv.samples, wv.sample_rate)
            index_lines.append(
                f"{war_id} {idx} {wv.sample_rate} {st['duration_s']} "
                f"{st['rms']} {st['peak']} {st['zcr']} {name}")
    (audition / "INDEX.txt").write_text("\n".join(index_lines) + "\n")

    blob = bytearray()
    bank: dict[tuple[int, int], int] = {}
    bank_entries: list[dict] = []
    id_to_bank: list[int] = []
    sound_rows: list[dict] = []
    for name, war_id, wave_idx in SOUNDS:
        ws = waves(war_id)
        if wave_idx >= len(ws):
            raise ValueError(f"{name}: WAR{war_id} has no wave {wave_idx}")
        wv = ws[wave_idx]
        rate = min(wv.sample_rate, RATE_CAP)
        key = (war_id, wave_idx)
        if key not in bank:
            s16 = resample_wave_s16(wv, rate)
            pcm8 = bytes((int(v) >> 8) & 0xFF for v in s16)
            if len(pcm8) & 1:
                pcm8 += b"\x00"
            bank[key] = len(bank_entries)
            bank_entries.append({
                "offset": len(blob),
                "samples": len(pcm8),
                "rate": rate,
            })
            blob += pcm8
        id_to_bank.append(bank[key])
        sound_rows.append({
            "id": len(sound_rows),
            "name": name,
            "war": war_id,
            "wave": wave_idx,
            "source_rate": wv.sample_rate,
            "rate": rate,
            "duration_s": round(len(wv.samples) / wv.sample_rate, 3),
        })

    if len(blob) > BUDGET_BYTES:
        raise ValueError(f"SFX bank {len(blob)} B exceeds budget {BUDGET_BYTES} B")

    out.mkdir(parents=True, exist_ok=True)
    (out / "SFX.BIN").write_bytes(bytes(blob))

    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "",
        "/* Generated by tools/prepare_stage_sfx.py from a user-provided ROM.",
        " * Sound mapping is provisional; see tools/prepare_stage_sfx.py SOUNDS. */",
        "",
        f"#define STAGE_SFX_FILE_BYTES {len(blob)}u",
        f"#define STAGE_SFX_COUNT {len(SOUNDS)}u",
        "",
    ]
    for sound_id, (name, _war, _idx) in enumerate(SOUNDS):
        lines.append(f"#define STAGE_SFX_{name} {sound_id}u")
    lines += [
        "",
        "typedef struct {",
        "    uint32_t offset;      /* absolute offset in SFX.BIN */",
        "    uint32_t samples;",
        "    uint32_t rate;",
        "} stage_sfx_sample_t;",
        "",
        f"#define STAGE_SFX_BANK_COUNT {len(bank_entries)}u",
        "static const stage_sfx_sample_t stage_sfx_samples[] = {",
    ]
    for entry in bank_entries:
        lines.append(
            f"    {{{entry['offset']}u, {entry['samples']}u, {entry['rate']}u}},")
    lines += [
        "};",
        "",
        "static const uint8_t stage_sfx_bank_index[] = {",
    ]
    for bank_idx in id_to_bank:
        lines.append(f"    {bank_idx}u,")
    lines += ["};", ""]
    (out / "stage_sfx_meta.h").write_text("\n".join(lines), encoding="ascii")

    report = {
        "sounds": sound_rows,
        "bank_entries": bank_entries,
        "bank_bytes": len(blob),
        "budget_bytes": BUDGET_BYTES,
        "file_sha256": hashlib.sha256(bytes(blob)).hexdigest(),
    }
    (out / "report_sfx.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="ascii")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    report = prepare(args.rom, args.out)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
