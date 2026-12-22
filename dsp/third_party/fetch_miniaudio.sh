#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
URL="https://raw.githubusercontent.com/mackron/miniaudio/0.11.21/miniaudio.h"
echo "Downloading miniaudio.h (0.11.21) into ${SCRIPT_DIR}/miniaudio.h ..."
curl -fL "${URL}" -o "${SCRIPT_DIR}/miniaudio.h"
echo "Done."
