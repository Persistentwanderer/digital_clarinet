# Physical PCB Build Notes — Option B (`Allwinner T113-S3`)

JLCPCB requires three files for PCB Assembly (PCBA): a **Gerber + Drill ZIP** (copper/mask/outline exported from KiCad or EasyEDA Pro), a **BOM CSV**, and a **CPL (Pick-and-Place) CSV**. Because copper traces and exact pad rotations must come from your CAD tool, this directory contains the complete **Option B (`Allwinner T113-S3`)** manufacturing package—4-layer stackup, zone floorplan, pin-level wiring map, JLCPCB-formatted BOM CSV ([`bom_option_b_t113s3.csv`](bom_option_b_t113s3.csv)) with verified LCSC part numbers, and a matching CPL placement map ([`cpl_option_b_floorplan.csv`](cpl_option_b_floorplan.csv))—ready to bring directly into EasyEDA Pro or KiCad.

> **Important Audio Stage Adjustment for Rev 1:** During datasheet verification, the `CS43131-CNZR` (`C965907`) requires **1.8 V digital I/O (`VL`)** and **1.8 V analog rails**, which would force extra level-shifters and a custom Linux driver against the T113-S3's 3.3 V I2S bus. The BOM uses **`ES8388` (`C365736`)** instead—3.3 V native I2S/I2C, integrated stereo headphone amp + Line-In, mainline T113-S3 Linux driver support, and 30,000+ LCSC stock. *(If you want higher SNR with zero I2C setup later, swap to `PCM5102APWR` `C107671` + an external headphone amp.)*

> **Critical Pin-Level Schematic Fixes (See [`t113s3_pinout.md`](t113s3_pinout.md)):**
> 1. **I2S / UART3 Pinmux Collision Resolved:** `I2S2` (`PB6`/`PB7`) collides with `UART3` (`PB6` TX3 / `PB7` RX3). `ES8388` audio is moved to **`I2S1` on Port G (`PG11`–`PG15`)**, keeping `PB6`/`PB7` free for the 2 Mbps ESP32-S3 COBS link, and **`UART4` (`PB2`/`PB3`)** is assigned as the Linux debug console.
> 2. **Internal 1.8 V LDO (`LDOA-OUT`) & Mandatory `DZQ` Pin:** T113-S3 Pin 28 (`LDOA-OUT`) generates the 1.8 V rail (`+1V8_LDOA`) for `VCC-PLL`, `VCC-RTC`, `VDD18-DRAM`, `VCC-LVDS`, and the 1.8 V `RESET` pull-up. Pin 47 (`DZQ`) requires a **240 Ω ±1% resistor** to `GND` for internal DDR3 calibration.

---

## 1. Board Geometry & 4-Layer JLCPCB Stackup

Design the spine PCB as a **160 × 28 mm** single-sided SMT board (all assembled parts on the **Top** layer to avoid double-sided SMT fees) sized to slide cleanly inside a 3D-printed clarinet bore cavity with four **M2.2 mounting holes** along the edges.

| Layer | Assignment | Routing Rule |
| --- | --- | --- |
| **L1 (Top)** | Signal + Components | All ICs, connectors, short I2S/UART/USB differential pairs (90 Ω USB D+/D−), and analog sensor traces |
| **L2 (Inner 1)** | **Solid `GND` Plane** | Unbroken reference ground plane; stitch analog audio/ADC return paths cleanly near `U6` (`ES8388`) and `U3`/`U4` (muxes) |
| **L3 (Inner 2)** | **Split Power Plane** | Copper pours for `+3V3_DIG`, `+1V5_DDR`, `+0V9_CORE`, and an isolated island for `+3V3_ANA` (ADC + audio) |
| **L4 (Bottom)** | Secondary Routing + Test Pads | Low-speed control signals, `J1`/`J2` mounting clearance, and bottom test pads for UART/SWD debug probing |

### Physical Zone Floorplan (160 mm Top-to-Bottom Along the Clarinet Bore)

Partitioning noise generators away from analog sensing and audio prevents digital whine in headphones and jitter on your 26 sensor channels:

| X-Zone (mm) | Functional Block | Key Parts | Critical Layout Rule |
| --- | --- | --- | --- |
| **0–24 mm** | **RF & Wireless Edge** | `U2` (`ESP32-S3-MINI-1-N8`) | Place PCB antenna overhanging or over a **copper-free keepout** on all 4 layers at X = 0–8 mm |
| **24–62 mm** | **26-Ch Analog Front-End** | `U3`, `U4` (`CD74HC4067`), `Q1` (`AO3400A`), `J4`–`J10` (`JST-SH`) | Power muxes and sensors strictly from `+3V3_ANA`; keep 30AWG sensor harness headers along the outer edges |
| **62–92 mm** | **Power Management** | `U7` (`TP4056`), `U8`–`U10` (`SY8089AAAC`), `U11` (`SGM2036-3.3`) | Tight buck switching loops (`L1`–`L3` within 3 mm of `U8`–`U10`); place LiPo JST-PH header here |
| **92–134 mm** | **DSP Core & Storage** | `U1` (`Allwinner T113-S3`), `Y1` (24 MHz), `J2` (`TF-01A` microSD), `J11` (UART4 Debug) | Keep `Y1` + `C18`/`C19` within 5 mm of `U1` X24IN/X24OUT; route `SMHC0` SD lines matched within 5 mm |
| **134–160 mm** | **Isolated Audio & Bell I/O** | `U6` (`ES8388`), `J3` (`PJ-320A` 3.5 mm TRS), `J1` (USB-C) | Isolate from buck inductors by at least 35 mm; feed `ES8388` `AVDD`/`HPVDD` from `+3V3_ANA` through a ferrite bead; exit `J1` & `J3` at bell end |

> **Ergonomic Control & I/O Update (Rev 1.1):** Relocate **USB-C (`J1`)**, the **4-LED battery gauge**, and **function buttons** to the **lower rear face** below the right thumb rest (clear of all playing fingers), and exit the **3.5 mm TRS headphone jack (`J3`)** straight out the **bottom/bell edge**. Expose `USB0_DP`/`USB0_DM` (`T113-S3`) on bottom test pads for emergency FEL flashing, and pull `t113_pwr_en` LOW to disable the `+1V5_DDR`/`+0V9_CORE` bucks during BLE-MIDI-only operation.

---

## 2. Core Schematic Connections (Netlist Guide)

### Power Tree & Sequencing

* **Input & LiPo Load-Sharing:** `VBUS_5V` (from `J1` USB-C, with `R1`/`R2` = 5.1 kΩ on `CC1`/`CC2`) feeds `U7` (`TP4056`, `R3` = 1.2 kΩ for 1 A charge) and Schottky diode `D1` (`SS34`) to `VSYS`. `Q2` (`AO3401A` P-MOSFET) disconnects `VBAT` when USB is plugged in so the clarinet plays safely while charging.
* **Three Digital Bucks (`SY8089AAAC`, $V_{FB} = 0.6\text{ V}$):**
  * `U8` (`+3V3_DIG`, 2 A): `R_top = 45.3k`, `R_bot = 10k` -> **3.32 V** -> powers `ESP32-S3`, `T113-S3` `VCC-IO`/`VCC-USB`, `TF-01A`, and `ES8388` `DVDD`.
  * `U9` (`+1V5_DDR`, 2 A): `R_top = 15k`, `R_bot = 10k` -> **1.50 V** -> powers `T113-S3` `VCC-DRAM` (internal 128 MB DDR3). Tie `EN` to switched `VSYS_DSP` via RC delay (`10k` + `1uF` for ~10 ms stagger).
  * `U10` (`+0V9_CORE`, 2 A): `R_top = 5.1k`, `R_bot = 10k` -> **0.906 V** -> powers `T113-S3` `VDD-SYS`/`VDD-CPU`. Tie `EN` to `+1V5_DDR` via RC delay (`10k` + `1uF` for ~10 ms stagger) so rails ramp cleanly (`3.3V -> 1.5V -> 0.9V`, clearing the 2 ms minimum).
* **Clean Analog Rail (`U11`, `SGM2036-3.3`):** Fed from `VSYS` -> outputs quiet **+3V3_ANA** exclusively for `XGZP6847A` breath sensor, `SS49E`/`QRE1113` sensors, `U3`/`U4` muxes, and `U6` (`ES8388`) analog supply.

### Inter-Chip & Peripheral Pin Map

| Link | Source Pin | Destination Pin | Notes |
| --- | --- | --- | --- |
| **USB MIDI / Config** | `J1` USB-C `D+/D-` | `U2` ESP32-S3 `GPIO20 (D+)`, `GPIO19 (D-)` | Native TinyUSB MIDI + WebSerial configurator |
| **Sensor Mux Bus** | `U2` `GPIO1..9` | Direct Breath/Bite, `U3`/`U4` `SIG` & `S0–S3`, `Q1` Gate | Identical to [`include/config.h`](../include/config.h) |
| **2 Mbps COBS Bridge** | `U2` `GPIO17 (TX1)` / `GPIO18 (RX1)` | `U1` T113-S3 `UART3_RX (PB7)` / `UART3_TX (PB6)` | Streams all 26 normalized floats at 500–1000 Hz |
| **Linux Debug Console** | `U1` T113-S3 `UART4` (`PB2` TX4 / `PB3` RX4) | `J11` (`C160404` 4-pin JST-SH) | 115200 baud U-Boot / kernel console (avoids `SMHC0` on `PF2`/`PF4`) |
| **Digital Audio (I2S1)** | `U1` T113-S3 `I2S1` (`PG11–PG15` MCLK/LRCK/BCLK/DIN0/DOUT0) | `U6` ES8388 `MCLK`, `LRCK`, `SCLK`, `ASDOUT`, `DSDIN` | 48 kHz / 24-bit stereo audio (`33 Ω` series resistors near `U1`) |
| **Codec Control (I2C)** | `U1` T113-S3 `TWI2` (`PE12/PE13`) | `U6` ES8388 `SCLK`/`SDATA` (with `4.7k` pull-ups) | Mainline Linux `es8388` driver volume & routing |
| **Boot & Soundbanks** | `U1` T113-S3 `SMHC0` (`PF0–PF5`) | `J2` `TF-01A` microSD (`D0–D3`, `CLK`, `CMD`) | Boots stripped Buildroot Linux + holds clarinet soundbanks |

### Sensor & Debug Connector Map (`J4`–`J11`)

Every carrier plate carries its own `+3V3_ANA` and `GND` via verified JST-SH right-angle headers (`C160404` 4-pin, `C160405` 6-pin, `C160406` 7-pin):

| Header | Carrier Plate | Verified LCSC | Exact Pinout |
| --- | --- | --- | --- |
| **`J4`** | Mouthpiece (Breath + Bite) | `C160404` (4-pin) | `3V3_ANA`, `IO1 (Breath)`, `IO2 (Bite)`, `GND` |
| **`J5`** | Upper Optical Holes (Thumb, L1–L3) | `C160406` (7-pin) | `3V3_ANA`, `C0`–`C3`, `IR_SINK`, `GND` |
| **`J6`** | Lower Optical Holes (R1–R3) | `C160405` (6-pin) | `3V3_ANA`, `C4`–`C6`, `IR_SINK`, `GND` |
| **`J7`** | RH Side Trills (Trill 1–4) | `C160405` (6-pin) | `3V3_ANA`, `C7`–`C10`, `GND` |
| **`J8`** | Register, Throat A/G♯, Slivers L/R | `C160406` (7-pin) | `3V3_ANA`, `C11`–`C15`, `GND` |
| **`J9`** | LH Pinky Cluster (4 keys) | `C160405` (6-pin) | `3V3_ANA`, `B0`–`B3`, `GND` |
| **`J10`** | RH Pinky Cluster (4 keys) | `C160405` (6-pin) | `3V3_ANA`, `B4`–`B7`, `GND` |
| **`J11`** | T113-S3 Linux Debug Console (`UART4`) | `C160404` (4-pin) | `3V3_DIG`, `PB2 (TX4)`, `PB3 (RX4)`, `GND` |

---

## 3. JLCPCB-Ready BOM (`bom_option_b_t113s3.csv`)

See [`bom_option_b_t113s3.csv`](bom_option_b_t113s3.csv). It uses JLCPCB's exact 4-column header (`Comment,Designator,Footprint,LCSC Part #`). Every LCSC code listed is verified against JLCPCB/LCSC; the three rows marked `PICK_JLC_BASIC` should be selected in EasyEDA/JLCPCB's Basic Parts picker at upload time so you get zero feeder fees and exact value/load-cap matching:

- `Y1` (`24MHz 12pF Crystal`, `OSC-SMD_4P-L3.2-W2.5`): `PICK_JLC_BASIC_24MHZ_3225`
- `Y2` (`32.768kHz 12.5pF Crystal`, `OSC-SMD_2P-L3.2-W1.5`): `PICK_JLC_BASIC_32K768_3215`
- `R17` (`15k 1% (1.5V Buck Top)`, `0603`): `PICK_JLC_BASIC_0603_15K`
- `R18` (`45.3k 1% (3.3V Buck Top)`, `0603`): `PICK_JLC_BASIC_0603_45K3`

*(Note: Add your 3.7 V LiPo 2-pin `JST-PH 2.0mm` header `J8`, 2× tiny SMD tactile buttons for ESP32 `BOOT`/`EN`, and optional 100 Ω QRE1113 LED resistors either on the spine or directly on your modular optical sensor carrier board.)*

---

## 4. JLCPCB CPL Floorplan Template (`cpl_option_b_floorplan.csv`)

See [`cpl_option_b_floorplan.csv`](cpl_option_b_floorplan.csv). This matches JLCPCB's exact Pick-and-Place CSV schema (`Designator,Mid X,Mid Y,Layer,Rotation`) for the **160 × 28 mm** spine origin `(0, 0)` at bottom-left. Use these coordinates to lay out the major components in KiCad or EasyEDA Pro, then **re-export the final CPL directly from your CAD tool** so every passive and JLCPCB rotation offset matches your generated Gerbers.

---

## 5. Fastest Workflow to Generate Uploadable Files for JLCPCB

1. **Use EasyEDA Pro (fastest JLCPCB path) or KiCad 8/9 + `Fabrication Toolkit` plugin:**
   * In **EasyEDA Pro**, every LCSC code in the BOM (`C5197687`, `C2913206`, `C98457`, `C365736`, etc.) already has official footprints and verified JLCPCB rotation offsets—just search by the `C`-number and drop them onto the schematic.
   * In **KiCad**, install **easyeda2kicad** or the **JLCPCB Tools** plugin (`bouni/kicad-jlcpcb-tools`) to pull those exact footprints and auto-export JLCPCB-compliant Gerber ZIP, BOM CSV, and rotation-corrected CPL CSV in one click.

2. **Run DRC & Check These 4 Critical Items Before Exporting:**
   * Confirm **0 copper** on all 4 layers under the `ESP32-S3-MINI-1-N8` antenna tip.
   * Verify `T113-S3` exposed thermal pad (`EP`) has a 3×3 or 4×4 array of **0.3 mm vias** tied straight to L2 `GND`.
   * Verify `USB D+` / `D−` pair impedance matches JLCPCB's **`JLC04161H-7628`** 4-layer stackup (~90 Ω differential).
   * Confirm `J3` (`PJ-320A` through-hole jack) is either hand-soldered by you (mark DNP in BOM to save wave-soldering cost) or included in Standard PCBA.

3. **Upload Settings on JLCPCB.com:**
   * **Layers:** `4` | **Thickness:** `1.6 mm` | **Impedance Control:** `Yes (JLC04161H-7628)` | **Finish:** `LeadFree HASL` or `ENIG`.
   * **PCBA Type:** Select **`Standard`** (required by JLCPCB because `ESP32-S3-MINI-1-N8` `C2913206` is a Standard-Only module).
   * **Assembly Side:** **`Top Side`** | **Qty:** `2` assembled out of `5` bare PCBs.
   * Always visually inspect JLCPCB's **3D / 2D Component Placement Preview** before paying—specifically check pin-1 dots on `U1` (`T113-S3`), `U6` (`ES8388`), `U3`/`U4`, and `U8`–`U10`.

---

## 6. Modular `atopile` Project (`e-clarinet-pcb/`)

A complete modular **atopile** (`>=0.9.0`) project is included in [`e-clarinet-pcb/`](e-clarinet-pcb/) to generate the KiCad schematic/PCB, solve passive values, and export JLCPCB BOM/CPL files:

- [`ato.yaml`](e-clarinet-pcb/ato.yaml) — Project manifest (`main.ato:EClarinetSpineBoard`)
- [`fetch_parts.sh`](e-clarinet-pcb/fetch_parts.sh) — Pulls all 20 verified LCSC footprints, pin maps, and 3D STEP models into `parts/` via `ato create part`
- [`main.ato`](e-clarinet-pcb/main.ato) — Top-level board wiring all 4 subsystems
- [`power.ato`](e-clarinet-pcb/power.ato) — USB-C, `TP4056`, load-sharing, 3× parametric `SY8089` bucks, and `SGM2036-3.3` analog LDO
- [`sensor_frontend.ato`](e-clarinet-pcb/sensor_frontend.ato) — `ESP32-S3-MINI-1-N8`, dual `CD74HC4067` muxes, `AO3400A` IR MOSFET, and `SH1.0-6P` modular headers
- [`t113_core.ato`](e-clarinet-pcb/t113_core.ato) — `Allwinner T113-S3`, 24 MHz & 32.768 kHz crystals, `DZQ`, 1.8 V `RESET`, `FEL`, `SMHC0` microSD, `I2S1`, `TWI2`, `UART3`, and `UART4`
- [`audio_es8388.ato`](e-clarinet-pcb/audio_es8388.ato) — `ES8388` codec, ferrite filter, AC-coupling caps, and `PJ-320A` 3.5 mm TRS jack

Build and open in KiCad:

```bash
cd pcb/e-clarinet-pcb
./fetch_parts.sh
ato build
```

## Pre-layout checks

Run `.venv/pcb/bin/python pcb/check.py` from the repository root to parse the board sources and check the connector and BOM mappings. After authenticating with atopile, run `./fetch_parts.sh` and `ato build` inside `pcb/e-clarinet-pcb`. Resolve any generated package name differences before layout.

The rear mode switch connects the MODE and GND pads. Closing it pulls the T113 gate control low and removes VSYS from the DDR and core buck inputs. The ESP32, analog supply and shared 3.3 V rail remain powered. Check rail sequencing, leakage through the I/O pins and back-powering before hardware use. This requires a hardware review before fabrication.

The USB0 fixture uses separate DP, DM, VBUS and GND pads. The VBUS pad shares the USB-C supply net. The footprint library, remaining BOM selections, switch placement and CPL coordinates still require layout verification.
