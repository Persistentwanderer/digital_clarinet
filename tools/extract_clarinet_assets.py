#!/usr/bin/env python3
"""
Extract phase-aligned single-cycle clarinet wavetables and a minimum-phase
wooden body Impulse Response (IR) from dry chromatic recordings (e.g.,
University of Iowa MIS anechoic samples or self-recorded WAV/AIFF files).

Outputs Daisy Seed / portable C++ headers:
  - clarinet_tables.h   (Q15 flash tables + SDRAM float unpacker)
  - clarinet_body_ir.h  (48 kHz minimum-phase body IR for FFT convolution)
"""

import argparse
import math
import re
from pathlib import Path
from typing import Dict, List, Optional, Tuple

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

TARGET_SR = 48000
DYN_NAMES = ("pp", "mf", "ff")
DYN_MAP = {
    "v1": 0, "v2": 1, "v3": 2,  # Bundled VSCO clarinet velocity layers
    "ppp": 0, "pp": 0, "p": 0, "soft": 0,
    "mp": 1, "mf": 1, "med": 1, "mid": 1,
    "f": 2, "ff": 2, "fff": 2, "loud": 2,
}
NOTE_SEMITONES = {
    "C": 0, "C#": 1, "DB": 1, "D": 2, "D#": 3, "EB": 3,
    "E": 4, "F": 5, "F#": 6, "GB": 6, "G": 7, "G#": 8,
    "AB": 8, "A": 9, "A#": 10, "BB": 10, "B": 11,
}


def parse_filename(path: Path) -> Tuple[Optional[int], int]:
    """
    Parse MIDI note and dynamic layer (0=pp, 1=mf, 2=ff) from filenames like:
      - BbClar.ff.E3.stereo.aif   (University of Iowa MIS)
      - Clarinet_Bb_mf_C#4.wav
      - E3_pp.wav / 60_ff.wav
    """
    tokens = [t for t in re.split(r"[._\-\s]+", path.stem) if t]
    midi_note: Optional[int] = None
    dyn_idx = 1  # Default to mf if unspecified

    for tok in tokens:
        low = tok.lower()
        if low in DYN_MAP:
            dyn_idx = DYN_MAP[low]
            continue

        # Match note + octave (e.g. E3, C#4, Bb5) - ignores "BbClar"
        m = re.fullmatch(r"([A-Ga-g])([#b]?)([1-7])", tok)
        if m:
            pitch = (m.group(1) + m.group(2)).upper()
            octave = int(m.group(3))
            if pitch in NOTE_SEMITONES:
                midi_note = (octave + 1) * 12 + NOTE_SEMITONES[pitch]
                continue

        # Match raw MIDI number (e.g., 52_mf.wav)
        if tok.isdigit() and 36 <= int(tok) <= 108:
            midi_note = int(tok)

    return midi_note, dyn_idx


def midi_to_hz(midi_note: int) -> float:
    return 440.0 * (2.0 ** ((midi_note - 69) / 12.0))


def load_mono_48k(path: Path) -> np.ndarray:
    audio, sr = sf.read(str(path), always_2d=True, dtype="float64")
    if not audio.size:
        return np.empty(0)
    mono = np.mean(audio, axis=1)
    mono -= np.mean(mono)
    if sr != TARGET_SR:
        g = math.gcd(int(sr), TARGET_SR)
        mono = resample_poly(mono, TARGET_SR // g, int(sr) // g)
    return mono


def extract_sustain_slice(x: np.ndarray, sr: int = TARGET_SR) -> np.ndarray:
    """Isolate the steady-state sustain window, skipping attack and decay tail."""
    win = max(1, int(0.02 * sr))
    rms = np.sqrt(np.convolve(x * x, np.ones(win) / win, mode="same") + 1e-12)
    peak = np.max(rms)
    active = np.where(rms > peak * 0.25)[0]
    if len(active) < int(0.08 * sr):
        return x

    start, end = active[0], active[-1]
    dur = end - start
    # Take middle 40% of active note (avoids reed attack chiff and release taper)
    s0 = start + int(0.30 * dur)
    s1 = start + int(0.70 * dur)
    s1 = min(len(x), max(s1, s0 + int(0.12 * sr)))
    return x[s0:s1]


def refine_f0(seg: np.ndarray, nominal_hz: float, sr: int = TARGET_SR) -> float:
    """Locate exact fundamental frequency within +/- 80 cents of nominal pitch."""
    n_fft = 1 << int(np.ceil(np.log2(max(len(seg), 16384))))
    n_fft = max(n_fft, 32768)
    w = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * w, n=n_fft))
    freqs = np.fft.rfftfreq(n_fft, 1.0 / sr)

    lo_hz = nominal_hz * (2.0 ** (-80.0 / 1200.0))
    hi_hz = nominal_hz * (2.0 ** (+80.0 / 1200.0))
    idx = np.where((freqs >= lo_hz) & (freqs <= hi_hz))[0]
    if len(idx) < 3:
        return nominal_hz

    k = idx[np.argmax(spec[idx])]
    if 0 < k < len(spec) - 1:
        # Parabolic interpolation on log-magnitude around FFT peak
        a = np.log(spec[k - 1] + 1e-12)
        b = np.log(spec[k] + 1e-12)
        c = np.log(spec[k + 1] + 1e-12)
        denom = a - 2.0 * b + c
        delta = 0.5 * (a - c) / denom if abs(denom) > 1e-12 else 0.0
        delta = float(np.clip(delta, -0.5, 0.5))
        return (k + delta) * sr / n_fft
    return float(freqs[k])


def extract_harmonics(
    seg: np.ndarray, f0: float, max_harmonics: int, sr: int = TARGET_SR
) -> Tuple[np.ndarray, float]:
    """
    Synchronous DFT evaluated at exact integer multiples k * f0 over an integer
    number of pitch periods -> zero spectral leakage & exact harmonic amplitudes.
    """
    period = sr / f0
    n_periods = max(8, min(60, int(len(seg) // period)))
    length = min(len(seg), int(round(n_periods * period)))
    x = seg[:length]
    w = np.hanning(length)
    w_sum = np.sum(w)
    xw = x * w
    t = np.arange(length, dtype=np.float64) / sr

    nyquist_limit = int((0.45 * sr) // f0)
    k_limit = min(max_harmonics, nyquist_limit)
    amps = np.zeros(max_harmonics, dtype=np.float64)

    for k in range(1, k_limit + 1):
        phase = 2.0 * np.pi * (k * f0) * t
        re = np.dot(xw, np.cos(phase))
        im = -np.dot(xw, np.sin(phase))
        amps[k - 1] = 2.0 * math.hypot(re, im) / w_sum

    rms_val = float(np.sqrt(np.mean(x * x) + 1e-12))
    return amps, rms_val


def synthesize_aligned_cycle(amps: np.ndarray, table_size: int) -> np.ndarray:
    """Zero-phase sine synthesis: 100% phase-aligned across all notes & dynamics."""
    n = np.arange(table_size, dtype=np.float64)
    y = np.zeros(table_size, dtype=np.float64)
    k_max = min(len(amps), table_size // 2 - 1)
    for k in range(1, k_max + 1):
        if amps[k - 1] > 1e-9:
            y += amps[k - 1] * np.sin(2.0 * np.pi * k * n / table_size)
    return y


def estimate_body_ir(
    harmonic_points: List[Tuple[float, float]],
    ir_len: int,
    sr: int = TARGET_SR,
) -> Tuple[np.ndarray, np.ndarray, np.ndarray]:
    """
    Estimate average wooden bore/bell formant curve from all extracted harmonics,
    strip the overall reed tilt, and return a minimum-phase IR via real cepstrum.
    """
    freqs = np.array([p[0] for p in harmonic_points], dtype=np.float64)
    mags_db = np.array([p[1] for p in harmonic_points], dtype=np.float64)

    # Fit linear tilt in log-frequency space (separates reed slope from wood formants)
    valid = (freqs >= 120.0) & (freqs <= 12000.0) & np.isfinite(mags_db)
    log_f = np.log2(freqs[valid])
    if log_f.size < 2 or np.ptp(log_f) == 0:
        # A single spectral peak cannot define a body response.
        return np.eye(1, ir_len)[0], np.array([0., sr / 2]), np.zeros(2)
    slope, intercept = np.polyfit(log_f, mags_db[valid], 1)
    residual_db = mags_db[valid] - (slope * log_f + intercept)

    # Smooth formant curve on a log-frequency grid (1/4-octave Gaussian kernel)
    grid_log_f = np.linspace(np.log2(80.0), np.log2(16000.0), 160)
    sigma_oct = 0.22
    env_db = np.zeros_like(grid_log_f)
    for i, gf in enumerate(grid_log_f):
        weights = np.exp(-0.5 * ((log_f - gf) / sigma_oct) ** 2)
        w_sum = np.sum(weights)
        env_db[i] = np.sum(weights * residual_db) / w_sum if w_sum > 1e-6 else 0.0

    # Gentle taper back to 0 dB at extreme sub-bass and ultrasonic edges
    grid_hz = 2.0 ** grid_log_f
    env_db = np.clip(env_db, -18.0, 15.0)
    env_db *= np.clip((grid_hz - 80.0) / 100.0, 0.0, 1.0)
    env_db *= np.clip((16000.0 - grid_hz) / 4000.0, 0.0, 1.0)

    # Map smoothed formant curve to linear FFT bins and convert via real cepstrum
    n_fft = 4096
    bin_hz = np.fft.rfftfreq(n_fft, 1.0 / sr)
    mag_db_bins = np.interp(bin_hz, grid_hz, env_db, left=0.0, right=0.0)
    mag_half = 10.0 ** (mag_db_bins / 20.0)
    mag_full = np.concatenate([mag_half, mag_half[-2:0:-1]])

    log_spec = np.log(np.maximum(mag_full, 1e-6))
    cep = np.fft.ifft(log_spec).real

    # Causal minimum-phase lifting window
    win = np.zeros(n_fft, dtype=np.float64)
    win[0] = 1.0
    win[1 : n_fft // 2] = 2.0
    win[n_fft // 2] = 1.0

    h_min = np.fft.ifft(np.exp(np.fft.fft(cep * win))).real
    ir = h_min[:ir_len].copy()

    # Short half-Hann fade on last 10% to prevent truncation click
    fade_n = max(8, ir_len // 10)
    fade = 0.5 * (1.0 + np.cos(np.linspace(0.0, np.pi, fade_n)))
    ir[-fade_n:] *= fade

    # Unit-energy normalization (preserves overall loudness during convolution)
    ir /= np.sqrt(np.sum(ir * ir) + 1e-12)
    return ir, grid_hz, env_db


def write_tables_header(
    out_path: Path,
    min_midi: int,
    max_midi: int,
    table_size: int,
    q15_tables: np.ndarray,
    rms_gains: np.ndarray,
) -> None:
    num_notes = max_midi - min_midi + 1
    num_dyns = len(DYN_NAMES)

    lines = [
        "#pragma once",
        "#include <cstdint>",
        "",
        "// Auto-generated by extract_clarinet_assets.py",
        "// Phase-aligned single-cycle clarinet wavetables (48 kHz, Q15 flash -> SDRAM float)",
        "",
        "#if defined(DSY_SDRAM_BSS)",
        "  #define CLARINET_SDRAM DSY_SDRAM_BSS",
        "#elif defined(STM32H750xx)",
        '  #define CLARINET_SDRAM __attribute__((section(".sdram_bss")))',
        "#else",
        "  #define CLARINET_SDRAM",
        "#endif",
        "",
        "namespace clarinet_assets {",
        "",
        f"constexpr int kSampleRate   = {TARGET_SR};",
        f"constexpr int kMinMidiNote  = {min_midi};",
        f"constexpr int kMaxMidiNote  = {max_midi};",
        f"constexpr int kNumNotes     = {num_notes};",
        f"constexpr int kNumDynamics  = {num_dyns};  // 0=pp, 1=mf, 2=ff",
        f"constexpr int kTableSize    = {table_size};",
        "",
        "// Measured relative RMS loudness per [note][dynamic] (normalized to max = 1.0)",
        f"static const float kRmsGain[kNumNotes][kNumDynamics] = {{",
    ]
    for n in range(num_notes):
        vals = ", ".join(f"{rms_gains[n, d]:.5f}f" for d in range(num_dyns))
        lines.append(f"    {{{vals}}},  // MIDI {min_midi + n}")
    lines.append("};")
    lines.append("")
    lines.append("// Compact Q15 peak-normalized single-cycle wavetables stored in Flash/QSPI")
    lines.append(f"static const int16_t kWaveQ15[kNumNotes][kNumDynamics][kTableSize] = {{")

    for n in range(num_notes):
        lines.append(f"  {{  // MIDI {min_midi + n}")
        for d in range(num_dyns):
            row = q15_tables[n, d]
            lines.append(f"    {{  // {DYN_NAMES[d]}")
            for i in range(0, table_size, 16):
                chunk = ", ".join(f"{int(v):6d}" for v in row[i : i + 16])
                lines.append(f"      {chunk},")
            lines.append("    },")
        lines.append("  },")
    lines.append("};")
    lines.append("")
    lines.extend([
        "// Unpacked float tables in Daisy Seed 64 MB SDRAM (call unpackTablesToSdram() once on boot)",
        "static CLARINET_SDRAM float gWaveFloat[kNumNotes][kNumDynamics][kTableSize];",
        "",
        "inline void unpackTablesToSdram() {",
        "  constexpr float kInvQ15 = 1.0f / 32767.0f;",
        "  for (int n = 0; n < kNumNotes; ++n) {",
        "    for (int d = 0; d < kNumDynamics; ++d) {",
        "      for (int i = 0; i < kTableSize; ++i) {",
        "        gWaveFloat[n][d][i] = static_cast<float>(kWaveQ15[n][d][i]) * kInvQ15;",
        "      }",
        "    }",
        "  }",
        "}",
        "",
        "}  // namespace clarinet_assets",
        "",
    ])
    out_path.write_text("\n".join(lines), encoding="utf-8")


def write_ir_header(out_path: Path, ir: np.ndarray) -> None:
    ir_len = len(ir)
    lines = [
        "#pragma once",
        "#include <cstdint>",
        "",
        "// Auto-generated by extract_clarinet_assets.py",
        f"// 48 kHz minimum-phase clarinet wooden body IR ({ir_len} samples = {1000.0 * ir_len / TARGET_SR:.1f} ms)",
        "",
        "namespace clarinet_assets {",
        "",
        f"constexpr int kBodyIrLength = {ir_len};",
        "",
        "static const float kBodyIr[kBodyIrLength] = {",
    ]
    for i in range(0, ir_len, 8):
        chunk = ", ".join(f"{float(v): .7f}f" for v in ir[i : i + 8])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        "}  // namespace clarinet_assets",
        "",
    ])
    out_path.write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="Extract Daisy Seed clarinet wavetables & body IR.")
    parser.add_argument("input_dir", type=Path, help="Folder of dry clarinet WAV/AIFF/FLAC files")
    parser.add_argument("-o", "--out-dir", type=Path, default=Path("generated_headers"),
                        help="Output directory for C++ headers")
    parser.add_argument("--table-size", type=int, default=512, choices=[256, 512, 1024],
                        help="Samples per single-cycle wavetable (default: 512)")
    parser.add_argument("--harmonics", type=int, default=64,
                        help="Max harmonics to extract per note (default: 64)")
    parser.add_argument("--ir-len", type=int, default=512,
                        help="Body IR length in samples at 48 kHz (default: 512 = 10.7 ms)")
    parser.add_argument("--deembed-body", action="store_true",
                        help="Flatten body formants out of wavetables (use if convolving wavetables with kBodyIr)")
    args = parser.parse_args()
    if args.harmonics < 1:
        parser.error("--harmonics must be positive")
    if not 8 <= args.ir_len <= 4096:
        parser.error("--ir-len must be between 8 and 4096")

    audio_files = sorted(
        p for p in args.input_dir.rglob("*")
        if p.suffix.lower() in {".wav", ".aif", ".aiff", ".flac"}
    )
    if not audio_files:
        raise SystemExit(f"No audio files found in {args.input_dir}")

    # 1. Analyze every audio file
    # extracted[(midi_note, dyn_idx)] = (harmonics_array, rms_val, f0_hz)
    extracted: Dict[Tuple[int, int], Tuple[np.ndarray, float, float]] = {}
    harmonic_points: List[Tuple[float, float]] = []

    print(f"{'File':<32} {'MIDI':>4} {'Dyn':>3} {'F0 (Hz)':>8} {'Err(c)':>7} {'Odd/Even':>9}")
    print("-" * 70)

    for path in audio_files:
        midi, dyn = parse_filename(path)
        if midi is None:
            print(f"[SKIP] Could not parse MIDI note from: {path.name}")
            continue

        x = load_mono_48k(path)
        if x.size < 3 or not np.isfinite(x).all() or np.max(np.abs(x)) < 1e-10:
            print(f"[SKIP] Empty, silent or invalid recording: {path.name}")
            continue
        seg = extract_sustain_slice(x)
        nom_hz = midi_to_hz(midi)
        f0 = refine_f0(seg, nom_hz)
        cents_err = 1200.0 * math.log2(f0 / nom_hz)
        amps, rms_val = extract_harmonics(seg, f0, args.harmonics)

        # Clarinet sanity check: ratio of odd (1,3,5,7) to even (2,4,6,8) harmonics
        odd_e = float(np.sum(amps[0:8:2] ** 2))
        even_e = float(np.sum(amps[1:8:2] ** 2)) + 1e-12
        odd_even_db = 10.0 * math.log10((odd_e + 1e-12) / even_e)

        extracted[(midi, dyn)] = (amps, rms_val, f0)
        print(f"{path.name[:32]:<32} {midi:>4d} {DYN_NAMES[dyn]:>3} {f0:>8.2f} {cents_err:>+7.1f} {odd_even_db:>+7.1f}dB")

        # Collect normalized harmonic peaks for global wooden body formant estimation
        peak_h = float(np.max(amps)) + 1e-12
        for k, a in enumerate(amps, start=1):
            if a > peak_h * 1e-3:
                harmonic_points.append((k * f0, 20.0 * math.log10(a / peak_h)))

    if not extracted:
        raise SystemExit("No valid clarinet samples parsed.")

    min_midi = min(k[0] for k in extracted)
    max_midi = max(k[0] for k in extracted)
    num_notes = max_midi - min_midi + 1
    num_dyns = len(DYN_NAMES)

    # 2. Estimate minimum-phase wooden body IR from chromatic harmonic envelope
    ir, grid_hz, env_db = estimate_body_ir(harmonic_points, args.ir_len)

    # 3. Fill missing dynamic layers & chromatic gaps via harmonic interpolation
    full_amps = np.zeros((num_notes, num_dyns, args.harmonics), dtype=np.float64)
    full_rms = np.zeros((num_notes, num_dyns), dtype=np.float64)

    for d in range(num_dyns):
        avail_notes = sorted(m for (m, dy) in extracted if dy == d)
        if not avail_notes:
            continue
        for m in range(min_midi, max_midi + 1):
            idx = m - min_midi
            if (m, d) in extracted:
                full_amps[idx, d], full_rms[idx, d], _ = extracted[(m, d)]
            else:
                lo = max((n for n in avail_notes if n < m), default=avail_notes[0])
                hi = min((n for n in avail_notes if n > m), default=avail_notes[-1])
                if lo == hi:
                    full_amps[idx, d], full_rms[idx, d], _ = extracted[(lo, d)]
                else:
                    alpha = (m - lo) / float(hi - lo)
                    a_lo, r_lo, _ = extracted[(lo, d)]
                    a_hi, r_hi, _ = extracted[(hi, d)]
                    full_amps[idx, d] = (1.0 - alpha) * a_lo + alpha * a_hi
                    full_rms[idx, d] = (1.0 - alpha) * r_lo + alpha * r_hi

    # If an entire dynamic layer was absent (e.g. only recorded mf), copy nearest dynamic
    present_dyns = [d for d in range(num_dyns) if np.max(full_rms[:, d]) > 0]
    for d in range(num_dyns):
        if d not in present_dyns:
            nearest = min(present_dyns, key=lambda pd: abs(pd - d))
            full_amps[:, d] = full_amps[:, nearest]
            full_rms[:, d] = full_rms[:, nearest]

    # 4. Synthesize phase-aligned single-cycle tables & pack to Q15
    q15_tables = np.zeros((num_notes, num_dyns, args.table_size), dtype=np.int16)
    rms_norm = full_rms / (np.max(full_rms) + 1e-12)

    for n in range(num_notes):
        f0_nom = midi_to_hz(min_midi + n)
        for d in range(num_dyns):
            amps = full_amps[n, d].copy()
            if args.deembed_body:
                # Divide out the body formant curve so downstream IR convolution isn't doubled
                k_freqs = np.arange(1, len(amps) + 1) * f0_nom
                formant_db = np.interp(k_freqs, grid_hz, env_db, left=0.0, right=0.0)
                amps /= 10.0 ** (formant_db / 20.0)

            cycle = synthesize_aligned_cycle(amps, args.table_size)
            peak = float(np.max(np.abs(cycle))) + 1e-12
            cycle_q15 = np.clip(np.round((cycle / peak) * 32767.0), -32767, 32767).astype(np.int16)
            q15_tables[n, d] = cycle_q15

    # 5. Export C++ headers
    args.out_dir.mkdir(parents=True, exist_ok=True)
    tables_h = args.out_dir / "clarinet_tables.h"
    ir_h = args.out_dir / "clarinet_body_ir.h"
    write_tables_header(tables_h, min_midi, max_midi, args.table_size, q15_tables, rms_norm)
    write_ir_header(ir_h, ir)
    sf.write(args.out_dir / "clarinet_body_ir.wav", ir, TARGET_SR, subtype="FLOAT")

    flash_kb = (q15_tables.nbytes + ir.nbytes) / 1024.0
    sdram_kb = (num_notes * num_dyns * args.table_size * 4) / 1024.0
    print("-" * 70)
    print(f"Exported MIDI {min_midi}..{max_midi} ({num_notes} notes x {num_dyns} dynamics x {args.table_size} samples)")
    print(f"  {tables_h}  ({flash_kb:.1f} KB Flash Q15 -> {sdram_kb:.1f} KB SDRAM float)")
    print(f"  {ir_h}      ({args.ir_len} samples @ 48 kHz = {1000.0 * args.ir_len / TARGET_SR:.1f} ms)")


if __name__ == "__main__":
    main()
