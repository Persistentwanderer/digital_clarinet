#!/usr/bin/env python3
"""Virtual Clarinet Mode B COBS Telemetry Simulator (Task 1.5).

Generates exact 118-byte Mode B binary telemetry packets matching
include/telemetry_cobs.h (magic=0xB2, version=0x01, CRC-16/CCITT, COBS + 0x00).

Modes:
  --self-test   Verify COBS/CRC round-trip, zero-byte stuffing, and corruption rejection
  --mode stdout Stream raw COBS frames to stdout
  --mode pty    Allocate a local PTY and stream COBS frames (prints PTY slave path)
"""

from __future__ import annotations

import argparse
import math
import os
import pty
import struct
import sys
import time
import tty
from typing import List, Tuple

MAGIC = 0xB2
VERSION = 0x01
NUM_CHANNELS = 26
# <BBHI26fBBh> + H (crc16) = 1+1+2+4+104+1+1+2 + 2 = 118 bytes
PAYLOAD_STRUCT = struct.Struct("<BBHI26fBBh")
RAW_SIZE = PAYLOAD_STRUCT.size + 2
MAX_ENCODED_SIZE = RAW_SIZE + 2  # +1 COBS overhead + 1 0x00 delimiter = 120 bytes

FLAG_BREATH_ON = 1 << 0
FLAG_REGISTER_ACTIVE = 1 << 1
FLAG_OVERBLOWN = 1 << 2
FLAG_SLEEPING = 1 << 3
NO_NOTE = 0xFF


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def cobs_encode(data: bytes) -> bytes:
    out = bytearray()
    code_idx = 0
    out.append(0)
    code = 1
    for b in data:
        if b == 0:
            out[code_idx] = code
            code_idx = len(out)
            out.append(0)
            code = 1
        else:
            out.append(b)
            code += 1
            if code == 0xFF:
                out[code_idx] = code
                code_idx = len(out)
                out.append(0)
                code = 1
    out[code_idx] = code
    return bytes(out)


def cobs_decode(data: bytes) -> bytes:
    if not data:
        raise ValueError("empty COBS input")
    if 0 in data:
        raise ValueError("embedded COBS delimiter")
    out = bytearray()
    idx = 0
    n = len(data)
    while idx < n:
        code = data[idx]
        if code == 0 or idx + code > n:
            raise ValueError("malformed COBS frame")
        idx += 1
        out.extend(data[idx : idx + code - 1])
        idx += code - 1
        if code < 0xFF and idx < n:
            out.append(0)
    return bytes(out)


def encode_telemetry_frame(
    seq: int,
    timestamp_us: int,
    channels: List[float],
    midi_note: int,
    pitch_bend: int,
    flags: int = 0,
) -> bytes:
    if len(channels) != NUM_CHANNELS:
        raise ValueError(f"expected {NUM_CHANNELS} channels, got {len(channels)}")
    clamped_bend = max(-8192, min(8191, int(pitch_bend)))
    body = PAYLOAD_STRUCT.pack(
        MAGIC,
        VERSION,
        seq & 0xFFFF,
        timestamp_us & 0xFFFFFFFF,
        *[float(c) for c in channels],
        midi_note & 0xFF,
        flags & 0xFF,
        clamped_bend,
    )
    crc = crc16_ccitt(body)
    raw = body + struct.pack("<H", crc)
    return cobs_encode(raw) + b"\x00"


def decode_telemetry_frame(frame: bytes) -> Tuple[int, int, List[float], int, int, int]:
    if frame.endswith(b"\x00"):
        frame = frame[:-1]
    raw = cobs_decode(frame)
    if len(raw) != RAW_SIZE:
        raise ValueError(f"bad decoded size {len(raw)} != {RAW_SIZE}")
    body = raw[:-2]
    actual_crc = struct.unpack("<H", raw[-2:])[0]
    expected_crc = crc16_ccitt(body)
    if actual_crc != expected_crc:
        raise ValueError(f"CRC mismatch: {actual_crc:#06x} != {expected_crc:#06x}")
    unpacked = PAYLOAD_STRUCT.unpack(body)
    magic, ver, seq, ts = unpacked[0], unpacked[1], unpacked[2], unpacked[3]
    if magic != MAGIC or ver != VERSION:
        raise ValueError(f"bad header: {magic:#x} v{ver}")
    channels = list(unpacked[4 : 4 + NUM_CHANNELS])
    midi_note = unpacked[4 + NUM_CHANNELS]
    flags = unpacked[5 + NUM_CHANNELS]
    pitch_bend = unpacked[6 + NUM_CHANNELS]
    return seq, ts, channels, midi_note, flags, pitch_bend


def synthesize_sample(t_sec: float) -> Tuple[List[float], int, int, int]:
    """Generate a repeating 8-second expressive clarinet phrase."""
    ch = [0.0] * NUM_CHANNELS
    phase = t_sec % 8.0

    # Smooth breath ADSR
    if phase < 0.25:
        breath = phase / 0.25
    elif phase < 7.2:
        breath = 0.72 + 0.14 * math.sin(2.0 * math.pi * 0.45 * phase)
    else:
        breath = max(0.0, (8.0 - phase) / 0.8) * 0.7
    ch[0] = max(0.0, min(1.0, breath))

    # Reed bite vibrato / bend (signed offset -8192..+8191)
    bite = 0.50 + 0.12 * math.sin(2.0 * math.pi * 5.2 * phase)
    ch[1] = max(0.0, min(1.0, bite))
    bend = int(round((bite - 0.50) * 8191 * 0.8))

    if phase < 2.0:
        # Chalumeau descending phrase (G4 -> C4)
        note = 67 - int(phase * 3.5)
        closed = min(4, int(phase * 2.5))
        for i in range(closed):
            ch[2 + i] = 1.0
    elif phase < 4.0:
        # Optical half-hole glissando sweep on L1-R3
        u = (phase - 2.0) / 2.0
        note = 64
        ch[2] = 1.0
        for idx in range(6):
            offset = idx * 0.1
            val = max(0.0, min(1.0, (u - offset) * 2.2))
            ch[3 + idx] = val
    elif phase < 6.0:
        # Reed-bite bend on Clarion G5
        note = 79
        ch[2] = ch[3] = ch[4] = ch[5] = 1.0
        ch[13] = 1.0  # Register key
        ch[1] = 0.50 + 0.35 * math.sin(2.0 * math.pi * 1.5 * (phase - 4.0))
        bend = int(round((ch[1] - 0.50) * 8191))
    else:
        # Rapid trill on RH Trill 1 (G4 <-> A4)
        trill_on = (int((phase - 6.0) * 14.0) % 2) == 0
        note = 69 if trill_on else 67
        ch[9] = 1.0 if trill_on else 0.0

    flags = 0
    if ch[0] >= 0.04:
        flags |= FLAG_BREATH_ON
    else:
        note = NO_NOTE
    if ch[13] > 0.5:
        flags |= FLAG_REGISTER_ACTIVE
    bend = max(-8192, min(8191, bend))
    return ch, note, bend, flags


def run_self_test() -> int:
    assert RAW_SIZE == 118, f"expected RAW_SIZE 118, got {RAW_SIZE}"
    assert MAX_ENCODED_SIZE == 120
    assert crc16_ccitt(b"123456789") == 0x29B1, "CRC-16/CCITT-FALSE check vector failed"

    # 1. Exact round-trip with zeros and expressive values
    for seq, ts in ((0, 0), (1, 0x00102000), (65535, 123456789)):
        ch, note, bend, flags = synthesize_sample(seq * 0.23)
        if seq == 0:
            ch = [0.0] * NUM_CHANNELS
            note, bend, flags = NO_NOTE, -1234, 0
        frame = encode_telemetry_frame(seq, ts, ch, note, bend, flags)
        assert frame.endswith(b"\x00")
        assert b"\x00" not in frame[:-1], "interior 0x00 byte found in COBS frame"
        assert len(frame) <= MAX_ENCODED_SIZE
        d_seq, d_ts, d_ch, d_note, d_flags, d_bend = decode_telemetry_frame(frame)
        assert d_seq == seq
        assert d_ts == ts
        assert d_note == note
        assert d_flags == flags
        assert d_bend == bend
        for a, b in zip(ch, d_ch):
            assert abs(a - b) < 1e-6

    # 2. Single-bit flip corruption rejection
    sample_ch, note, bend, flags = synthesize_sample(2.7)
    frame = encode_telemetry_frame(42, 50000, sample_ch, note, bend, flags)
    for i in range(len(frame) - 1):
        corrupted = bytearray(frame)
        corrupted[i] ^= 0x01
        try:
            decode_telemetry_frame(bytes(corrupted))
            raise AssertionError(f"corrupted byte {i} was accepted")
        except ValueError:
            pass

    # 3. Worst-case wire time check at 2 Mbps (10 bits/byte)
    wire_us = math.ceil(MAX_ENCODED_SIZE * 10 * 1_000_000 / 2_000_000)
    assert wire_us < 1000, f"packet exceeds 1 ms budget: {wire_us} us"

    print(
        f"PASS: Mode B COBS self-test OK (raw={RAW_SIZE}B, max_enc={MAX_ENCODED_SIZE}B, "
        f"crc_check=0x29B1, wire_time={wire_us}us @ 2Mbps)"
    )
    return 0


def stream_loop(write_fn, rate_hz: float, duration_s: float) -> None:
    dt = 1.0 / max(1.0, rate_hz)
    t0 = time.monotonic()
    seq = 0
    try:
        while True:
            now = time.monotonic()
            elapsed = now - t0
            if duration_s > 0 and elapsed >= duration_s:
                break
            ch, note, bend, flags = synthesize_sample(elapsed)
            frame = encode_telemetry_frame(seq, int(elapsed * 1_000_000), ch, note, bend, flags)
            write_fn(frame)
            seq += 1  # Only the wire field wraps at 16 bits.
            next_t = t0 + seq * dt
            sleep_s = next_t - time.monotonic()
            if sleep_s > 0:
                time.sleep(sleep_s)
    except (BrokenPipeError, KeyboardInterrupt):
        pass


def main() -> int:
    parser = argparse.ArgumentParser(description="Virtual Clarinet Mode B COBS Simulator")
    parser.add_argument("--self-test", action="store_true", help="Run round-trip and CRC fuzz checks")
    parser.add_argument("--mode", choices=("stdout", "pty"), default="stdout", help="Output transport")
    parser.add_argument("--rate", type=float, default=500.0, help="Packet rate in Hz (default 500)")
    parser.add_argument("--duration", type=float, default=0.0, help="Seconds to run (0 = infinite)")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    if args.mode == "pty":
        master_fd, slave_fd = pty.openpty()
        tty.setraw(slave_fd)  # Preserve binary bytes, including CR and control codes.
        slave_name = os.ttyname(slave_fd)
        print(f"PTY ready: {slave_name} (rate={args.rate:.0f} Hz)", file=sys.stderr, flush=True)
        try:
            stream_loop(lambda b: os.write(master_fd, b), args.rate, args.duration)
        finally:
            os.close(master_fd)
            os.close(slave_fd)
    else:
        out = sys.stdout.buffer
        stream_loop(lambda b: (out.write(b), out.flush()), args.rate, args.duration)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
