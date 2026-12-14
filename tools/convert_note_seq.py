#!/usr/bin/env python3
"""Convert one DS SSEQ track into a Saturn-native note score + PCM8 sample bank.

Spike converter for native SCSP sequencing: the DS sequence is executed with
the same offline executor the ADX/CD-DA renders use, but instead of mixing
samples to PCM on the host, the referenced SWAR waves are packed as a PCM8
bank and every note becomes a score event (tick, sample, gate, volume, pan,
pitch) that an SH-2 sequencer plays through sat_sound_play. The loop section
[first loop jump .. next loop jump) is emitted so the score loops seamlessly
on the hardware; notes sounding across the loop start are dropped in this
spike. An oracle WAV of the same loop segment (the existing offline renderer)
is written alongside for correlation checks against captured SCSP output.

Outputs (all under --out): note_seq_data.h/.c, oracle.wav, report.json.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.sm64ds_pipeline.filesystem import Filesystem
from tools.sm64ds_pipeline.sdat import (
    SdatArchive,
    _collect_sseq_events,
    parse_sbnk,
    render_sseq_pcm_s16be,
    resample_wave_s16,
)

TICKS_PER_SEC = 600  # score tick resolution (10 ticks per 60 Hz frame)
PITCH_MIN = 0.125
PITCH_MAX = 8.0


def _fmt_s8_rows(raw: bytes) -> str:
    rows = []
    for idx in range(0, len(raw), 16):
        vals = [b - 256 if b >= 128 else b for b in raw[idx : idx + 16]]
        rows.append("    " + ", ".join(f"{v:4d}" for v in vals) + ",")
    return "\n".join(rows)


def render_loop_oracle(sdat: SdatArchive, seq_name: str, rate: int,
                       start_sec: float, end_sec: float) -> bytes:
    """Stereo s16be PCM of [start_sec, end_sec) from the offline renderer."""
    pcm, frames = render_sseq_pcm_s16be(
        sdat, seq_name, sample_rate=rate, channels=2,
        max_seconds=end_sec + 0.5,
    )
    frame_bytes = 4
    a = int(round(start_sec * rate)) * frame_bytes
    b = int(round(end_sec * rate)) * frame_bytes
    if a < 0 or b > len(pcm) or b <= a:
        raise ValueError(f"loop segment {start_sec}..{end_sec}s outside render "
                         f"of {frames} frames ({frames / rate:.2f}s)")
    return pcm[a:b]


def collect_track(sdat: SdatArchive, seq_name: str, *, rate: int = 22050,
                  max_seconds: float = 300.0, scale: float = 1.1) -> dict:
    """Collect one sequence's loop-section score and referenced sample bank.

    Returns loop bounds, bank rows (PCM8 payloads under "pcm8") and score
    events, shared by the C emitter (convert) and the disc packer
    (tools/prepare_stage_music.py). Default scale 1.1: fitted so captured
    SCSP RMS matches the oracle (scale 1.6 measured 1.45x oracle RMS with
    occasional peak clipping)."""
    if seq_name not in sdat.seq_by_name:
        raise ValueError(f"unknown sequence {seq_name!r}")
    seq_idx = sdat.seq_by_name[seq_name]
    sseq, _bank_id, seq_vol, war_ids, sbnk = sdat.read_seq_info(seq_idx)
    insts = parse_sbnk(sbnk)
    loop_info: dict = {}
    events, _total = _collect_sseq_events(
        sseq, max_seconds=max_seconds, loop_info=loop_info)
    if "loop_start_sec" not in loop_info:
        raise ValueError(f"{seq_name} has no loop jump within {max_seconds}s")
    loop_start = loop_info["loop_start_sec"]
    loop_end = loop_info["loop_end_sec"]
    loop_ticks = int(round((loop_end - loop_start) * TICKS_PER_SEC))
    seq_gain = (seq_vol / 127.0) ** 1.4

    waves_cache: dict[int, list] = {}

    def waves(war_id: int):
        if war_id not in waves_cache:
            waves_cache[war_id] = sdat.decode_swar_waves(war_id)
        return waves_cache[war_id]

    bank: dict[tuple[int, int], int] = {}   # (war, swav) -> bank index
    bank_rows: list[dict] = []
    score: list[dict] = []
    skipped_pitch = 0
    notes_in_loop = 0
    for ev in events:
        if not (loop_start <= ev.start_sec < loop_end):
            continue
        notes_in_loop += 1
        if ev.program >= len(insts) or insts[ev.program] is None:
            continue
        nd = insts[ev.program].resolve(ev.note)
        if nd is None or nd.swar_slot >= len(war_ids):
            continue
        war_id = war_ids[nd.swar_slot]
        if war_id == 0xFFFF:
            continue
        ws = waves(war_id)
        if nd.swav_id >= len(ws):
            continue
        wv = ws[nd.swav_id]
        semitones = (ev.note + ev.transpose - nd.base_note) \
            + (ev.bend / 127.0) * ev.bend_range
        ratio = 2.0 ** (semitones / 12.0)
        if not (PITCH_MIN <= ratio <= PITCH_MAX):
            skipped_pitch += 1
            continue
        key = (war_id, nd.swav_id)
        if key not in bank:
            s16 = resample_wave_s16(wv, rate)
            if len(s16) > 65535:
                raise ValueError(f"sample WAR{war_id}#{nd.swav_id} is "
                                 f"{len(s16)} samples at {rate} Hz (limit 65535)")
            pcm8 = bytes((v >> 8) & 0xFF for v in s16)
            if len(pcm8) & 1:
                pcm8 += b"\x00"  # SCSP DMA needs even byte counts
            loop_start_out = int(round(wv.loop_start * rate / wv.sample_rate)) \
                if wv.loop else 0
            bank[key] = len(bank_rows)
            bank_rows.append({
                "war": war_id, "swav": nd.swav_id,
                "source_rate": wv.sample_rate, "source_samples": len(wv.samples),
                "samples": len(pcm8), "loop": bool(wv.loop),
                "loop_start": loop_start_out,
                "loop_end": (len(pcm8) - 1) if wv.loop else 0,
                "pcm8": pcm8,
            })
        amp = seq_gain * ((ev.vel / 127.0) ** 1.6) * ((ev.vol / 127.0) ** 1.5) \
            * ((ev.expr / 127.0) ** 1.5)
        volume = max(0, min(255, int(round(amp * 255.0 * scale))))
        pan_val = max(0, min(127, ev.pan + nd.pan - 64))
        pan = int(round((pan_val - 64) * 15 / 64.0))
        tick = int(round((ev.start_sec - loop_start) * TICKS_PER_SEC))
        gate = max(3, int(round(ev.dur_sec * TICKS_PER_SEC)))
        gate = min(gate, loop_ticks - tick)
        if gate <= 0:
            continue
        score.append({
            "tick": tick, "sample": bank[key], "gate": gate,
            "volume": volume, "pan": pan,
            "pitch": int(round(ratio * 65536.0)),
        })
    score.sort(key=lambda e: e["tick"])

    # Peak (gate-only) polyphony of the emitted score.
    max_poly = 0
    active_until: list[int] = []
    for e in score:
        active_until = [t for t in active_until if t > e["tick"]]
        active_until.append(e["tick"] + e["gate"])
        max_poly = max(max_poly, len(active_until))

    return {
        "sequence": seq_name,
        "seq_vol": seq_vol,
        "loop_start_sec": loop_start,
        "loop_end_sec": loop_end,
        "loop_ticks": loop_ticks,
        "bank_rows": bank_rows,
        "score": score,
        "notes_in_loop": notes_in_loop,
        "notes_skipped_pitch": skipped_pitch,
        "max_polyphony_gate": max_poly,
    }


def convert(rom: Path, seq_name: str, out: Path, *, rate: int = 22050,
            max_seconds: float = 300.0, scale: float = 1.1) -> dict:
    fs = Filesystem.from_file(rom)
    sdat = SdatArchive(fs.read("data/sound_data.sdat"))
    track = collect_track(sdat, seq_name, rate=rate,
                          max_seconds=max_seconds, scale=scale)
    loop_start = track["loop_start_sec"]
    loop_end = track["loop_end_sec"]
    loop_ticks = track["loop_ticks"]
    bank_rows = track["bank_rows"]
    score = track["score"]
    notes_in_loop = track["notes_in_loop"]
    skipped_pitch = track["notes_skipped_pitch"]
    max_poly = track["max_polyphony_gate"]
    seq_vol = track["seq_vol"]

    out.mkdir(parents=True, exist_ok=True)
    header = """#pragma once
#include <stdint.h>

/* Generated by tools/convert_note_seq.py from a user-provided ROM. */
typedef struct {
    const int8_t *samples;
    uint32_t sample_count;
    uint32_t sample_rate;
    uint16_t loop_start;
    uint16_t loop_end;
    uint8_t loop;
} note_seq_sample_t;

typedef struct {
    uint32_t tick;    /* score tick (1/600 s) from score start */
    uint16_t sample;  /* index into note_seq_samples */
    uint16_t gate;    /* note duration in ticks */
    uint16_t volume;  /* 0..255 */
    int16_t pan;      /* -15..15 */
    uint32_t pitch;   /* 16.16 playback-rate ratio */
} note_seq_event_t;

extern const note_seq_sample_t note_seq_samples[];
extern const uint32_t note_seq_sample_count;
extern const note_seq_event_t note_seq_events[];
extern const uint32_t note_seq_event_count;
extern const uint32_t note_seq_length_ticks;  /* loop length; score restarts here */
"""
    (out / "note_seq_data.h").write_text(header, encoding="ascii")

    lines = ['#include "note_seq_data.h"', ""]
    for i, row in enumerate(bank_rows):
        sym = f"note_seq_sample_{i}_pcm"
        lines.append(f"static const int8_t {sym}[{len(row['pcm8'])}u] = {{")
        lines.append(_fmt_s8_rows(row["pcm8"]))
        lines.append("};")
        lines.append("")
    lines.append(f"const note_seq_sample_t note_seq_samples[] = {{")
    for i, row in enumerate(bank_rows):
        lines.append(
            f"    {{note_seq_sample_{i}_pcm, {row['samples']}u, {rate}u, "
            f"{row['loop_start']}u, {row['loop_end']}u, "
            f"{1 if row['loop'] else 0}u}},")
    lines.append("};")
    lines.append(
        f"const uint32_t note_seq_sample_count = {len(bank_rows)}u;")
    lines.append("")
    lines.append("const note_seq_event_t note_seq_events[] = {")
    for e in score:
        lines.append(
            f"    {{{e['tick']}u, {e['sample']}u, {e['gate']}u, "
            f"{e['volume']}u, {e['pan']}, {e['pitch']}u}},")
    lines.append("};")
    lines.append(f"const uint32_t note_seq_event_count = {len(score)}u;")
    lines.append(f"const uint32_t note_seq_length_ticks = {loop_ticks}u;")
    (out / "note_seq_data.c").write_text("\n".join(lines) + "\n", encoding="ascii")

    oracle = render_loop_oracle(sdat, seq_name, rate, loop_start, loop_end)
    with wave.open(str(out / "oracle.wav"), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(rate)
        # Renderer emits big-endian s16; WAV needs little-endian.
        le = bytearray(len(oracle))
        le[0::2] = oracle[1::2]
        le[1::2] = oracle[0::2]
        w.writeframes(bytes(le))

    report = {
        "sequence": seq_name,
        "seq_vol": seq_vol,
        "loop_start_sec": round(loop_start, 3),
        "loop_end_sec": round(loop_end, 3),
        "loop_seconds": round(loop_end - loop_start, 3),
        "loop_ticks": loop_ticks,
        "notes_in_loop": notes_in_loop,
        "notes_emitted": len(score),
        "notes_skipped_pitch": skipped_pitch,
        "max_polyphony_gate": max_poly,
        "sample_rate": rate,
        "scale": scale,
        "bank_samples": [
            {k: v for k, v in row.items() if k != "pcm8"} for row in bank_rows
        ],
        "bank_pcm8_bytes": sum(len(r["pcm8"]) for r in bank_rows),
        "bank_pcm8_sha256": hashlib.sha256(
            b"".join(r["pcm8"] for r in bank_rows)).hexdigest(),
    }
    (out / "report.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="ascii")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--seq", default="NCS_BGM_CHIJOU")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--rate", type=int, default=22050)
    parser.add_argument("--max-seconds", type=float, default=300.0)
    parser.add_argument("--scale", type=float, default=1.1,
                        help="per-voice volume scale before the 0..255 clamp")
    args = parser.parse_args()
    report = convert(args.rom, args.seq, args.out, rate=args.rate,
                     max_seconds=args.max_seconds, scale=args.scale)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
