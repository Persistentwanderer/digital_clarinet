# Digital clarinet

The ESP32-S3 scans the sensors and sends USB/BLE MIDI or Mode B telemetry. The C++20 synth accepts Mode B frames on a serial port or standard input.

## Local setup

From the repository root, using Python 3.12, CMake, a C++20 compiler and Node.js 20 or newer, run

```sh
python3.12 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
export PLATFORMIO_CORE_DIR="$PWD/.venv/pio"
pio test -e native
pio run -e esp32s3
./tools/sim/check.sh
node tools/test_telemetry.mjs
export PLAYWRIGHT_BROWSERS_PATH="$PWD/.venv/browsers"
python -m playwright install chromium --only-shell
python tools/webserial/check_mock.py
```

The optional PCB tools use a separate Python 3.14 environment. Run `uv venv --python 3.14 .venv/pcb` and `uv pip install --python .venv/pcb/bin/python atopile==0.15.9`. The main board imports parts that are absent from this checkout. See [PCB notes](pcb/README.md) and review the part mappings before using the fetch script.

## Audio and sensors

Follow the [DSP build instructions](dsp/README.md). To hear a simulated phrase with a body response derived from the bundled sustain recordings, run from the repository root

```sh
python tools/extract_clarinet_assets.py samples/VSCO-2-CE_Clarinet/susLong -o generated_headers
python tools/sim/virtual_clarinet.py --duration 8 | dsp/build/clarinet_audition --stdin-cobs --soundbanks generated_headers
```

Use one instrument and articulation per extraction. The extractor maps VSCO velocity layers v1, v2 and v3 to pp, mf and ff. It writes the C++ tables and a mono 48 kHz `clarinet_body_ir.wav`. The synth loads this impulse response at startup, with a maximum of 4096 samples. Missing or invalid responses fall back to the built-in formants. The T113 service looks in `/data/soundbanks`.

Open [WebSerial](tools/webserial/index.html) in Chrome or Edge for mock data or a live USB connection. Connecting requests `STREAM:1`. Standard MIDI mode mirrors sensors to USB at 50 Hz. Send `SET_MODE:1` to enable full-rate Mode B on UART1 at 2,000,000 baud and `SET_MODE:0` to return to MIDI. Use `SAVE_NVS` to persist settings.

## Calibration protocol

Send one UTF-8 command per line, or send a zero byte, a COBS block containing the command bytes followed by a little-endian CRC-16/CCITT-FALSE, and a final zero byte. Binary commands omit the newline. Replies are text. The maximum recommended command length is 128 bytes.

Use `SET_DEBOUNCE 12`, `SET_HYST 3 0.45 0.65`, `SET_BREATH_CURVE 0.02 1 1.6`, `CAL_CAPTURE_REST`, `CAL_CAPTURE_PRESSED` and `DUMP_CONFIG` for tuning. `SET_IDLE 900` restores the 15-minute timeout. A value of zero disables auto-sleep.

## Other offline checks

Run `./cad/export_stls.sh` with OpenSCAD to check all 17 meshes. Use `--jigs` for the six CI exports. See the [Linux verification guide](os/t113-s3/README.md) for the kernel headers and the [board checks](pcb/README.md) for the optional PCB tooling.
