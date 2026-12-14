#!/usr/bin/env python3
"""Compare a captured SCSP audio dump against the offline oracle render.

The capture is the harness probe's --dump-audio output (44.1 kHz stereo s16le);
the oracle is convert_note_seq.py's loop-segment WAV. Alignment uses the RMS
envelope (10 ms hops): the best lag is fitted per window, so a linear clock
ratio difference between the emulated ms timer and the audio sample clock
(the harness shows ~0.17 %) does not masquerade as a content mismatch.
Reports envelope correlation, spectrogram cosine similarity, RMS ratio and
peak/clipping per window, plus the fitted drift.
"""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import numpy as np

HOP_S = 0.010
CAPTURE_RATE = 44100


def envelope(x: np.ndarray, rate: float) -> np.ndarray:
    hop = int(rate * HOP_S)
    n = len(x) // hop
    return np.sqrt(np.mean(x[: n * hop].reshape(n, hop) ** 2, axis=1))


def slide_corr(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    """Correlation of b slid over a at every offset (both mean-removed)."""
    a = a - a.mean()
    b = b - b.mean()
    size = 1 << (len(a) + len(b)).bit_length()
    num = np.fft.irfft(
        np.fft.rfft(a, size) * np.conj(np.fft.rfft(b, size)), size
    )[: len(a) - len(b) + 1]
    cs = np.concatenate(([0.0], np.cumsum(a)))
    cs2 = np.concatenate(([0.0], np.cumsum(a * a)))
    energy = cs2[len(b):] - cs2[:-len(b)] - (cs[len(b):] - cs[:-len(b)]) ** 2 / len(b)
    return num / np.sqrt(np.maximum(energy, 1e-9) * np.dot(b, b))


def best_lag(env_cap, env_orc, cap_start_s, orc_start_s, dur_s=8.0, search_s=2.0):
    """(lag_seconds, corr) of oracle[orc_start..] inside capture near cap_start."""
    seg = env_orc[int(orc_start_s / HOP_S): int((orc_start_s + dur_s) / HOP_S)]
    lo = max(0, int((cap_start_s - search_s) / HOP_S))
    hi = int((cap_start_s + search_s + dur_s) / HOP_S)
    window = env_cap[lo:hi]
    if len(seg) == 0 or len(window) < len(seg):
        return 0.0, 0.0
    corr = slide_corr(window, seg)
    index = int(np.argmax(corr))
    lag = (lo + index) * HOP_S - cap_start_s
    return lag, float(corr[index])


def spectrogram(x: np.ndarray, rate: int, target: int = 11025) -> np.ndarray:
    step = int(rate // target)
    n = len(x) // step * step
    x = x[:n].reshape(-1, step).mean(axis=1)
    frame, hop = 512, 256
    window = np.hanning(frame)
    return np.array([
        np.abs(np.fft.rfft(x[s: s + frame] * window))
        for s in range(0, len(x) - frame, hop)
    ])


def spectrogram_cosine(a: np.ndarray, b: np.ndarray) -> float:
    a = a / np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)
    b = b / np.maximum(np.linalg.norm(b, axis=1, keepdims=True), 1e-9)
    return float(np.mean(np.sum(a * b, axis=1)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--oracle", type=Path, required=True)
    parser.add_argument("--capture", type=Path, required=True,
                        help="probe --dump-audio s16le stereo 44.1 kHz")
    parser.add_argument("--loop-start-offset", type=float, default=None,
                        help="capture time (s) of oracle t=0; fitted if omitted")
    args = parser.parse_args()

    with wave.open(str(args.oracle)) as w:
        raw = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2")
        oracle = raw.astype(np.float64).reshape(-1, 2).mean(axis=1)
        oracle_rate = w.getframerate()
    capture = np.frombuffer(args.capture.read_bytes(), dtype="<i2")
    capture = capture.astype(np.float64).reshape(-1, 2).mean(axis=1)

    env_orc = envelope(oracle, oracle_rate)
    env_cap = envelope(capture, CAPTURE_RATE)
    loop_seconds = len(oracle) / oracle_rate

    if args.loop_start_offset is None:
        # Fit: where does oracle[2s..12s] sit in the first 40 s of capture?
        seg = env_orc[int(2 / HOP_S): int(12 / HOP_S)]
        corr = slide_corr(env_cap[: int(40 / HOP_S)], seg)
        index = int(np.argmax(corr))
        loop_start = index * HOP_S - 2.0
        fit_corr = float(corr[index])
    else:
        loop_start = args.loop_start_offset
        fit_corr = None

    windows = []
    lags = []
    for start in range(0, int(loop_seconds) - 8, 10):
        lag, corr = best_lag(env_cap, env_orc, loop_start + start, float(start))
        lags.append((start, lag))
        windows.append({
            "oracle_start_s": start,
            "lag_ms": round(lag * 1000.0, 1),
            "envelope_corr": round(corr, 4),
        })
    if len(lags) >= 2:
        drift_ms_per_s = (lags[-1][1] - lags[0][1]) / (lags[-1][0] - lags[0][0]) * 1000.0
    else:
        drift_ms_per_s = 0.0

    spec_orc = spectrogram(oracle, oracle_rate)
    spec_cap = spectrogram(capture[int(loop_start * CAPTURE_RATE):], CAPTURE_RATE)
    hop_s = 256 / 11025
    spec_windows = {}
    for label, start in (("early", 5), ("late", int(loop_seconds) - 25)):
        if start < 0:
            continue
        a = spec_orc[int(start / hop_s): int((start + 20) / hop_s)]
        b = spec_cap[int(start / hop_s): int((start + 20) / hop_s)]
        n = min(len(a), len(b))
        if n > 0:
            spec_windows[label] = round(spectrogram_cosine(a[:n], b[:n]), 4)

    mid = capture[int((loop_start + 10) * CAPTURE_RATE):
                  int((loop_start + 20) * CAPTURE_RATE)]
    orc_mid = oracle[int(10 * oracle_rate): int(20 * oracle_rate)]
    rms_ratio = float(np.sqrt(np.mean(mid ** 2)) / max(np.sqrt(np.mean(orc_mid ** 2)), 1.0))

    report = {
        "loop_seconds": round(loop_seconds, 3),
        "loop_start_in_capture_s": round(loop_start, 3),
        "initial_envelope_corr": None if fit_corr is None else round(fit_corr, 4),
        "drift_ms_per_s": round(drift_ms_per_s, 3),
        "windows": windows,
        "spectrogram_cosine": spec_windows,
        "rms_ratio_10_20s": round(rms_ratio, 3),
        "capture_peak": int(np.abs(capture).max()),
        "clip_fraction_over_32000": round(
            float(np.mean(np.abs(capture) > 32000)), 6),
        "scope": "Envelope/spectrogram agreement after per-window lag fit; "
                 "waveform correlation is not used (frame-quantized onsets).",
    }
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
