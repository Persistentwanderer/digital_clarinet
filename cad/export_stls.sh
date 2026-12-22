#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

if command -v openscad >/dev/null 2>&1; then
  OPENSCAD="$(command -v openscad)"
elif [[ -x "/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD" ]]; then
  OPENSCAD="/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD"
else
  echo "ERROR: openscad CLI not found on PATH or /Applications/OpenSCAD.app" >&2
  exit 1
fi

DIST_DIR="dist"
mkdir -p "$DIST_DIR"

export_stl() {
  local output="$1"
  shift
  "$OPENSCAD" --hardwarnings --export-format asciistl -o "$output" "$@"
  python3 check_stls.py "$output"
}

export_jigs() {
  echo "Exporting jig print plates to cad/${DIST_DIR}/ ..."
  export_stl "${DIST_DIR}/mouthpiece_bleed_barrel_plate.stl" \
    -D 'render_mode="print_plate"' jigs/mouthpiece_bleed_barrel.scad

  export_stl "${DIST_DIR}/optical_ring_test_jig_plate.stl" \
    -D 'render_mode="print_plate"' jigs/optical_ring_test_jig.scad

  export_stl "${DIST_DIR}/trill_4key_plate.stl" \
    -D 'render_mode="print_plate"' jigs/trill_4key_plate.scad

  for depth in 2.0 2.5 3.5; do
    echo "Exporting ${DIST_DIR}/qre_sled_${depth}mm.stl ..."
    export_stl "${DIST_DIR}/qre_sled_${depth}mm.stl" \
      -D 'render_mode="qre_sled"' \
      -D "optical_well_depth=${depth}" \
      jigs/optical_ring_test_jig.scad
  done
}

export_body() {
  mkdir -p stl
  local PARTS=(
    barrel
    bleed_plugs
    upper_front
    upper_rear
    lower_front
    lower_rear
    end_cap
    plate_trills
    plate_lh_pinky
    plate_rh_pinky
    all_levers
  )
  for part in "${PARTS[@]}"; do
    echo "Exporting stl/${part}.stl ..."
    export_stl "stl/${part}.stl" -D "PART=\"${part}\"" assembly.scad
  done
}

case "${1:-all}" in
  --jigs)
    export_jigs
    ;;
  --body)
    export_body
    ;;
  all)
    export_jigs
    export_body
    ;;
  *)
    echo "Usage: $0 [--jigs|--body|all]" >&2
    exit 1
    ;;
esac

echo "Done!"
