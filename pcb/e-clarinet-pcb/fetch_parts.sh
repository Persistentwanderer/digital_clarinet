#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"


# Verified LCSC Part Numbers for Option B (T113-S3 + ESP32-S3 + ES8388)
PARTS=(
  "C5197687"  # Allwinner T113-S3 (eLQFP-128, 128MB DDR3 internal)
  "C2913206"  # Espressif ESP32-S3-MINI-1-N8
  "C98457"    # TI CD74HC4067SM96 (16-ch analog mux, SSOP-24)
  "C365736"   # Everest ES8388 (3.3V stereo I2S codec + headphone amp, QFN-28)
  "C16581"    # TP4056 LiPo charger (ESOP-8)
  "C78988"    # Silergy SY8089AAAC 2A buck converter (SOT-23-5)
  "C92402"    # SGM2036-3.3YN5G/TR low-noise 3.3V LDO (SOT-23-5)
  "C20917"    # AO3400A N-MOSFET (IR LED switch, SOT-23)
  "C15127"    # AO3401A P-MOSFET (USB/LiPo load share, SOT-23)
  "C8678"     # SS34 Schottky diode (SMA)
  "C408335"   # 2.2uH 4.5A shielded power inductor (MWSA0402S-2R2MT)
  "C1015"     # Sunlord GZ2012D101TF 100R@100MHz 800mA ferrite bead (0805 Basic)
  "C9002"     # YXC 24MHz 20pF SMD3225 crystal (JLCPCB Basic)
  "C32346"    # Seiko Epson 32.768kHz 12.5pF SMD3215 crystal
  "C165948"   # TYPE-C-31-M-12 16-pin USB-C receptacle
  "C91145"    # TF-01A push-push microSD card slot
  "C2884926"  # PJ-320A 3.5mm stereo TRS headphone jack
  "C160404"   # JST SM04B-SRSS-TB 4-pin 1.0mm SMD (Mouthpiece + T113 UART4 debug)
  "C160405"   # JST SM06B-SRSS-TB 6-pin 1.0mm SMD (Lower Optical, Trills, LH/RH Pinky)
  "C160406"   # JST SM07B-SRSS-TB 7-pin 1.0mm SMD (Upper Optical, Register/Throat/Slivers)
  "C295747"   # JST S2B-PH-SM4-TB 2-pin 2.0mm SMD LiPo battery header
  "C318884"   # TS-1187A-B-A-B SMD tactile switch (RESET/BOOT/FEL)
)

for lcsc in "${PARTS[@]}"; do
  echo "Fetching LCSC ${lcsc}..."
  echo "0" | ato create part -s "${lcsc}"
done

echo "Done. Check parts/ folder names and align imports in *.ato if any MPN folder differs."
