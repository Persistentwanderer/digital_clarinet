#!/usr/bin/env bash
set -euo pipefail

OPENSCAD="/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD"
mkdir -p stl

PARTS=(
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
  "$OPENSCAD" -o "stl/${part}.stl" -D "PART=\"${part}\"" assembly.scad
done

echo "Done! All STLs written to cad/stl/"
