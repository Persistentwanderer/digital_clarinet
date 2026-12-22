#!/bin/sh
set -eu

TARGET_DIR="$1"

mkdir -p "${TARGET_DIR}/data"
chmod 755 "${TARGET_DIR}/etc/init.d/S50audio-mixer"
chmod 755 "${TARGET_DIR}/etc/init.d/S90clarinet-dsp"
