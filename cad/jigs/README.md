# Testing Jigs & Full Build BOM

This directory contains the bench testing jigs (zero-support parametric OpenSCAD files) and the full build/spares BOM spreadsheet used to validate breath, bite, optical tone-hole, and Hall key mechanics before committing to the full clarinet body and custom spine PCB.

---

## BOM Sheet: [`testing_jigs_and_full_build_bom.csv`](testing_jigs_and_full_build_bom.csv)

### What's Built Into the Sheet

* **Grouped by Jig & Build Phase:** Separates items cleanly across *Shared Bench Core*, *Jig 1 (Mouthpiece Barrel)*, *Jig 2 (Optical Depth Block)*, *Jig 3 (4-Key Trill Plate)*, *Extra Caution Consumables*, and *Optional Phase 3 Prep*.
* **Two Quantity Columns:** Shows the bare minimum `Jig Qty` alongside a buffered `Order Qty (Full + Spares)` so a single order covers all 26 channels plus losses from SMD soldering, dropped micro-springs/magnets, and mechanical feel experiments.
* **Live Tracking Columns:** Fill in `Unit Cost (EUR)` and update `Order Status` to `Ordered` to track per-line totals, running EUR total, and line items ordered (note: exported as CSV values; re-enable spreadsheet formulas if importing back into Google Sheets / Excel).

### Top Ordering Gotchas

* **Sensors (easy wrong variants):** Buy **3.3 V Analog `XGZP6847A`** (not 5 V or I2C `XGZP6847D`), **linear `SS49E`/`OH49E`** (not digital `A3144` switches), and **bare `QRE1113GR`** or analog-only boards (avoid any module with an `LM393` comparator or blue trimpot).
* **Optical Block Tuning Buffer:** Includes both `100 Ω` and `150 Ω` LED resistors, extra `4.7 kΩ` / `22 kΩ` phototransistor tuning resistors, and a reminder to print Jig 2 in **matte black filament** so internal IR reflections don't wash out half-hole shading.
* **Key Feel A/B Testing:** Splits micro-springs into both `0.25 mm` (light) and `0.30 mm` (medium) wire packs so you can dial in lever snap on Jig 3 without waiting on a second shipment.
* **Connector Sizes Synced:** Pre-crimped `JST-SH 1.0 mm` entry includes `4P`, `6P`, and `7P` sets matching the corrected carrier-plate pinout (`4P` = mouthpiece / `UART4` debug, `6P` = lower optical / trills / pinkies, `7P` = upper optical / register-throat-slivers).

---

## Jig 1: Mouthpiece Bleed Barrel & Bite Mount ([`mouthpiece_bleed_barrel.scad`](mouthpiece_bleed_barrel.scad))

### Verified Sizing, Airflow & Magnetic Geometry

* **Yamaha / Boehm mouthpiece fit:** The upper socket uses a `22.6 mm` bore (`22.5 mm` standard Boehm upper barrel socket plus `0.1 mm` FDM clearance) with a `1.2 mm` top bevel so cork inserts cleanly without peeling, transitioning into a `42.7°` self-supporting conical funnel (`5.05 mm` bottom female socket with internal grip beads for airtight `3×5 mm` silicone tubing) that drains condensation downward with no flat pooling ledges.
* **Three calibrated swappable bleed plugs:** Modeled via orifice flow ($C_d \approx 0.65$) against the `0–10 kPa` `XGZP6847A` range:
  * `1.8 mm` (1 notch): tight resistance, ~5.0 kPa at 150 mL/s
  * `2.2 mm` (2 notches): realistic B♭ clarinet feel, ~2.2 kPa at 150 mL/s and ~6.2 kPa at 250 mL/s
  * `2.6 mm` (3 notches): free-blowing, ~3.2 kPa at 250 mL/s
* **Linear `3×1 mm` N52 reed bite window:** Across a `19.0 mm` Yamaha 4C facing (`1.05 mm` tip opening), a `3×1 mm` N52 magnet flexing `0.5 mm` away from the `SS49E` at a `1.5 → 2.0 mm` starting air gap shifts field strength from ~680 G to ~444 G (~260 mV / ~320 ADC counts on 3.3 V) without saturating the Hall element.
* **2-axis bite boom clearances:** The vertical mast provides `26 mm` of height travel (`22–48 mm` above the barrel rim to clear any ligature and sit right below your lower lip), while the radial slider provides `8.0 mm` of inward reach (`X = 8.5–16.5 mm` from bore center) using only BOM `M2 × 3 mm` brass heat-set inserts and `M2 × 6 / 8 mm` screws.
* **Gravity-protected `XGZP6847A` saddle:** Sits on the rear (`-X`) flat face above the bottom T-drain so its `3 mm` nozzle faces downward; warm condensation drops straight out the bottom bleed plug rather than pooling inside the silicon die.

### Print & Bench Assembly Notes

* **Slicer settings:** Print in PLA+ or PETG at `0.16 mm` or `0.20 mm` layer height, **4 perimeters** (keeps the `barrel_body` funnel airtight), `25%` infill, **supports OFF** (`render_mode = "print_plate"`).
* **Test cork fit before installing inserts:** Slide your Yamaha 4C mouthpiece into `barrel_body` right off the print bed. If it feels too loose or tight, tweak `socket_id` by ±0.15 mm and reprint barrel alone.
* **Condensate-safe T-drain plumbing:**
  1. Cut a ~25 mm stub of `3×5 mm` silicone tubing, push one end `12 mm` deep into the bottom of `barrel_body`, and push the top barb of your `3 mm` T-junction into the other end.
  2. Cut a second ~20 mm stub for the bottom barb of the T-junction and press in the 2-notch `2.2 mm` bleed plug to start.
  3. Strap the `XGZP6847A` onto the `-X` rear saddle with its `3 mm` nozzle pointing straight down, then loop a ~60 mm length of `3×5 mm` tubing from the T-junction's side barb up through the rear C-clip and onto the sensor nozzle. Wire `Pin 3 = GND`, `Pin 4 = +3.3 V`, `Pin 5 = OUT (GPIO 1)`, leaving `Pins 1, 2, 6` unconnected.
* **Dialing in the `SS49E` reed bite mount:**
  1. Heat-set two `M2 × 3 mm` inserts into the front rib of `barrel_body` and one into `slide_nut`, then bolt `bite_mast` on with two `M2 × 6 mm` screws.
  2. Slide the `SS49E` up into `bite_sensor_head` with its marked/chamfered sensitive face pointing `-X` (toward the reed), add a toothpick dab of CA on the back of the package, and thread one `M2 × 8 mm` screw from the outer `+Y` side through `bite_mast` and `bite_sensor_head` into `slide_nut`.
  3. Place a ~1.0 mm strip of silicone between the synthetic reed tip and mouthpiece rails (stops unwanted squeaking while keeping elastic bite travel), glue a `3×1 mm` N52 magnet onto the reed vamp just below your lower lip line, loosen the single `M2 × 8 mm` screw to set a ~1.5–2.0 mm rest air gap, and lock it down.

---

## Jig 2: Concentric QRE1113 Optical Well + Hinged Ring Key ([`optical_ring_test_jig.scad`](optical_ring_test_jig.scad))

A 3-part, zero-support FDM test block featuring a removable matte-black `QRE1113GR` optical chimney sled so you can swap optical well depths (`2.0 mm`, `2.5 mm`, `3.5 mm`) in 5-minute prints without unpinning the hinged ring key.

### Verified Kinematics & Clearances

* **Symmetrical ±3.95° ring travel (`2.0 mm` vertical stroke):** Putting the `2.0 mm` dowel hinge at mid-stroke cuts horizontal ring foreshortening to `0.13 mm`, leaving `0.87 mm` minimum radial clearance between the moving ring (`9.6 mm` ID / `14.0 mm` OD) and the stationary matte-black chimney (`7.6 mm` OD).
* **Flush acoustic sealing:** When pressed onto the `1.0 mm` silicone down-stop pad, the ring top (`17.4 mm`) lands `0.1 mm` below the matte-black chimney rim (`17.5 mm`) so your fingertip seals cleanly onto the optical hole while depressing the ring.
* **Linear, non-saturating `SS49E` magnetic window:** A `9.0 mm` tail moves the `2×1 mm` N52 magnet across a `1.1 mm → 2.34 mm` face-to-face gap (`0.5 mm` silicone up-stop + `0.6 mm` printed roof), keeping flux inside the `SS49E`'s linear range (~690 G → ~190 G, roughly 500 mV / 600+ ADC counts of clean swing on 3.3 V).
* **Datasheet-matched sensor pockets:** Sized to the `QRE1113GR` (`3.6 × 2.9 × 1.7 mm` body, `4.8 mm` gull-wing span) and flat TO-92 `SS49E` (`4.1 × 3.0 × 1.6 mm` body).

### Print & Bench Assembly Notes

* **Slicer settings:** Print in **matte black PLA+ or PETG** at `0.16 mm` or `0.20 mm` layer height, 3 perimeters, `25%` infill, **supports OFF** (`render_mode = "print_plate"`).
* **Reaming the hinge:** Hand-ream the `ring_key` axle bore (`1.95 mm`) with your `2.0 mm` H7 reamer until a `2.0 mm` dowel pin spins with zero drag. Lightly ream or press-fit the pin into the two outer clevis towers (`1.85 mm`) so the pin stays captured in the base.
* **Sensor installation order:**
  1. Heat-set two `M2 × 3 mm` brass inserts into the underside of `base_block`.
  2. Solder 4× `30AWG` wires directly to your bare `QRE1113GR`, feed them down through `qre_sled`, and seat the chip onto the printed shelf with a toothpick drop of CA on the underside (keep glue clear of the optical face). Bolt `qre_sled` in from underneath with two `M2 × 6 mm` screws.
  3. Slide the `SS49E` into the right-hand slot with its marked/chamfered sensitive face pointing **UP** until it bottoms out at the `21.0 mm` stop.
  4. Stick a `3.5 × 4 mm` piece of `1.0 mm` silicone on the debossed down-stop pad, stick `0.5 mm` silicone on the up-stop pedestal above the `SS49E`, drop a `3 × 7 mm` micro-spring into the spring pocket, press-glue a `2×1 mm` N52 magnet into the tail, and pin `ring_key` in place.
* **Rapid optical depth A/B testing:** Change `optical_well_depth` to `2.0`, `2.5`, and `3.5`, set `render_mode = "qre_sled"`, and print three sleds in ~15 minutes to plot the exact IR reflection curve vs. ring depression on your ESP32-S3.

---

## Jig 3: 4-Key Stacked RH Side Trill Carrier Plate ([`trill_4key_plate.scad`](trill_4key_plate.scad))

Sized to bolt directly onto a `28 mm` stepped rectangular clarinet side wall while doubling as a standalone bench test jig.

### Verified Kinematics, Crosstalk & Print Design

* **Compact modular footprint (`28.0 × 67.0 × 9.0 mm` base):** Matches a stepped rectangular clarinet side wall with 4× M2 counterbored mounting holes (`Y = ±29.5 mm`) so this exact jig transfers onto the final body without redesign.
* **Two `2.0 × 25 mm` dowel pins, zero custom cutting:** At `12.0 mm` key pitch (`7.6 mm` paddle width, `4.4 mm` finger gap, `3.6 mm` inner clevis walls), two standard `25 mm` stainless dowel pins slip in from opposite ends and engage `1.6 mm` into the shared center wall.
* **Negligible neighbor crosstalk (under 0.5%):** Each `2×1 mm` N52 tail magnet sweeps across a `1.10 → 2.79 mm` face-to-face gap (~615 G → ~123 G, roughly ~540 mV / 650+ ADC counts at 3.3 V), while an adjacent magnet `12.0 mm` away induces only ~2.1 G (~2 mV).
* **Side-printed levers (zero supports, stronger arms):** In `render_mode = "print_plate"`, all 4 trill keys lay flat on their side so the `2.0 mm` axle bores print vertically (round before H7 reaming), layer lines run lengthwise down the lever arm, and both front/tail undersides include tip chamfers so levers land squarely on the silicone stops instead of dragging on bare plastic.

### Print & Bench Assembly Notes

* **Slicer settings:** Print in PLA+ or PETG at `0.16 mm` layer height, 3 perimeters, `25%` infill, **supports OFF** (`render_mode = "print_plate"`).
* **Spring A/B testing built in:** Drop `0.25 mm` wire springs into Keys 1 & 2 and `0.30 mm` wire springs into Keys 3 & 4 so you can immediately feel the snap difference side-by-side under one finger before committing to spring stiffness for the rest of the horn.
* **Reaming & pinning:** Hand-ream all 4 `trill_key` bores to `2.00 mm` H7 so they pivot effortlessly. Lightly pass the reamer into the outer clevis walls (`1.85 mm`) only if the `25 mm` pins bind—you want a snug slip fit in the clevis and zero friction in the levers.
* **Wiring to your 6-pin JST-SH header (`J7`):**
  1. Bend each `SS49E`'s 3 legs 90° downward right behind the package (leaving ~1.5 mm clearance so legs don't stress the resin), insulate with `1.0 mm` heat-shrink, and slide all four sensors into the rear slots with their marked/chamfered sensitive faces pointing **UP**.
  2. Bus all four `VCC` (Pin 1) legs together and all four `GND` (Pin 2) legs together along the `3.2 × 2.6 mm` underside wire trough using `30AWG` silicone wire, then run those 2 power rails plus the 4 individual `OUT` (Pin 3) leads out one end directly to a 6-pin JST-SH plug (`3V3_ANA`, `Trill 1`, `Trill 2`, `Trill 3`, `Trill 4`, `GND`).
* **Magnet polarity:** Mark the North face of all four `2×1 mm` N52 magnets before gluing them flush into the tails so every key moves ADC voltage in the exact same direction.
