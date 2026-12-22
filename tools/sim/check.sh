#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
python3 tools/sim/virtual_clarinet.py --self-test
python3 -m unittest discover -s tools/sim
c++ -std=c++17 -Iinclude tools/sim/check_firmware.cpp -o "$work/check"
PYTHONPATH=tools/sim python3 - > "$work/frames" <<'PY'
import sys
import virtual_clarinet as sim

for i in range(4000):
    ch, note, bend, flags = sim.synthesize_sample(i / 500)
    sys.stdout.buffer.write(sim.encode_telemetry_frame(65000 + i, 2000 * i, ch, note, bend, flags))
PY
"$work/check" < "$work/frames"
