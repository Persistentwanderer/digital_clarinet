# Electronic Clarinet — Portable C++20 Hybrid DSP (`dsp/`)

Zero-allocation, lock-free C++20 clarinet physical-modeling starter engine built to audition on **macOS (CoreAudio via `miniaudio`)** now and cross-compile directly to **Option B (`Allwinner T113-S3` dual Cortex-A7 + `ES8388` ALSA)** later.

## Architecture
- `include/clarinet_dsp/telemetry.hpp` — Mode B 26-channel COBS + CRC-16/CCITT binary wire protocol (122 bytes raw, ~0.63 ms at 2 Mbps UART).
- `include/clarinet_dsp/dsp_math.hpp` — Fixed-size power-of-2 cubic Hermite fractional delay line, one-pole smoothers, biquad formants, DC blocker, and `-0.5 dBFS` soft safety limiter.
- `include/clarinet_dsp/clarinet_model.hpp` & `src/clarinet_model.cpp` — Frequency-adaptive single-reed waveguide (chalumeau odd harmonics, clarion register-vent overblow, optical half-hole shading, SS49E reed-bite bend/stiffness, 3-band wooden grenadilla body formant bank).
- `apps/audition_main.cpp` — Real-time 48 kHz stereo `miniaudio` playback (`--demo`, `--stdin-cobs`, or `--serial /dev/cu.usbmodem...` at 2 Mbps).
- `tests/offline_test.cpp` — Headless COBS/CRC fuzz tests, 24-bit WAV phrase renders (`01_chromatic_registers.wav` .. `04_rapid_side_trill.wav`), NaN/Inf/peak assertions, and 32/64-sample CPU benchmark.

## Quick Start on macOS
```bash
# Optional: pre-fetch miniaudio.h locally (otherwise CMake FetchContent pulls it automatically)
chmod +x third_party/fetch_miniaudio.sh && ./third_party/fetch_miniaudio.sh

# Configure & build with AddressSanitizer + UBSan enabled for tests
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCLARINET_ENABLE_SANITIZERS=ON
cmake --build build -j

# Run offline WAV unit tests & CPU benchmark
ctest --test-dir build --output-on-failure
# Listen to generated 24-bit WAV renders:
afplay build/wav_out/01_chromatic_registers.wav

# Audition live on macOS CoreAudio (64-sample / 1.33 ms block)
./build/clarinet_audition --demo --block 64

# Later, connect live ESP32-S3 Mode B COBS stream:
./build/clarinet_audition --serial /dev/cu.usbmodem1101 --block 32

```

## Cross-Compiling for Allwinner T113-S3 (ARMv7-A NEON)

```bash
cmake -S . -B build-t113 \
  -DCMAKE_C_COMPILER=arm-linux-gnueabihf-gcc \
  -DCMAKE_CXX_COMPILER=arm-linux-gnueabihf-g++ \
  -DCMAKE_BUILD_TYPE=Release \
  -DCLARINET_TARGET_T113_NEON=ON
cmake --build build-t113 -j
# On T113-S3 (pinned to isolated core 1, reading ESP32-S3 on UART3):
taskset -c 1 ./clarinet_audition --serial /dev/ttyS3 --block 32

```

