// =============================================================================
// E-Clarinet S3 (26-Channel All-Analog) — Slim 28 mm Grip + Compact 2x2 Clusters
// Units: millimeters (mm). Datum Z = 0 at top of barrel, Z = 545 at bell end.
// =============================================================================

$fn = 64;
EPS = 0.05;

// --- Dual-Diameter Body Envelope ---
BODY_OD         = 28.0;   // Slim hand-zone grip OD (clears 18 mm CD74HC4067 muxes)
BODY_R          = BODY_OD / 2;
POD_OD          = 38.0;   // Lower electronics pod OD (clears 25.4 mm ESP32-S3)
POD_R           = POD_OD / 2;
BARREL_TOP_OD   = 31.5;   // Thickened collar around 22.6 mm cork + CH_BITE SS49E
WALL_THICK      = 3.2;
TENON_WALL      = 2.4;
SPLIT_Y         = -4.5;   // Rear-offset clamshell seam: Front (Y >= -4.5), Rear (Y <= -4.5)

// Axial Section Boundaries (Z_UPPER_END = 282 clears both RH Trill & LH Pinky plates)
Z_BARREL_END    = 65.0;   // Section A: Mouthpiece barrel (0..65)
Z_UPPER_END     = 282.0;  // Section B: Slim Upper Joint (65..282)
Z_FLARE_START   = 408.0;  // Start of conical transition from 28 mm -> 38 mm OD
Z_FLARE_END     = 432.0;  // End of conical transition (start of 38 mm ESP32 pod)
Z_LOWER_END     = 515.0;  // Section C: Lower Joint + ESP32 pod (282..515)
Z_TOTAL         = 545.0;  // Section D: Bell End Cap (515..545)

// Tenon Slip-Joint Geometry
TENON_LEN       = 12.0;
CAP_TENON_LEN   = 9.0;
TENON_CLEARANCE = 0.25;

// --- Verified Hardware Footprints & Print Tolerances ---
// ESP32-S3-DevKitC-1 (62.74 x 25.4 mm) — sits in 38 mm Lower Pod (Z 435.2..498.8)
ESP32_L         = 63.6;
ESP32_W         = 26.2;
ESP32_H         = 14.0;
ESP32_Z_CENTER  = 467.0;

// CD74HC4067 16-ch Mux Breakouts (40-41 x 18 mm) — centered in slim 28 mm bays
MUX_L           = 42.0;
MUX_W           = 19.0;
MUX_H           = 10.0;
MUX_A_Z_CENTER  = 188.0;  // Upper bay (Z 167..209)
MUX_B_Z_CENTER  = 342.0;  // Lower bay (Z 321..363)

// SS49E Linear Hall Sensor (TO-92: 4.06 x 3.0 x 1.57 mm)
SS49E_W         = 4.35;
SS49E_H         = 3.40;
SS49E_D         = 1.90;

// QRE1113GR SMD Optical Sensor (3.6 x 2.9 x 1.7 mm)
QRE_L           = 3.90;
QRE_W           = 3.20;
QRE_H           = 1.95;
QRE_WELL_DEPTH  = 2.75;   // Tune from 3-hole depth jig (2.0 / 2.75 / 3.5 mm)
QRE_FINGER_D    = 10.2;
QRE_APERTURE_D  = 6.8;

// Mechanical Key Hardware
DOWEL_REAM_D    = 1.85;   // Ream with 2.0 mm H7 hand reamer -> silky 2.00 mm bore
MAGNET_KEY_D    = 2.15;   // Press-fit pocket for 2x1 mm N52 disc
MAGNET_KEY_H    = 1.15;
SPRING_POCKET_D = 3.40;   // Blind pocket for 3 mm OD x 6-8 mm micro spring
SPRING_POCKET_H = 3.00;

// M2 Fasteners & Heat-Set Inserts (M2x3 mm brass inserts + M2x6/8 mm screws)
M2_INSERT_D     = 3.20;
M2_INSERT_H     = 3.60;
M2_CLEAR_D      = 2.30;
M2_HEAD_D       = 4.20;
M2_HEAD_H       = 2.20;

// Mouthpiece Barrel & Plumbing
YAMAHA_CORK_ID  = 22.6;   // Measure your exact Yamaha cork; adjust +/- 0.2 mm
BARREL_SOCKET_H = 26.0;
BLEED_PLUG_OD   = 8.0;
TUBE_PORT_D     = 5.2;

// --- Coordinate Helpers ---
function z_world(z_mm) = Z_TOTAL - z_mm;
function clock_rot(hr) = -(hr % 12) * 30;  // 12:00 -> 0 deg (+Y), 3:00 -> -90 deg (+X)

module place_on_body(z_mm, clock_hr, r_offset = 0) {
    translate([0, 0, z_world(z_mm)])
        rotate([0, 0, clock_rot(clock_hr)])
            translate([0, BODY_R + r_offset, 0])
                children();
}

// --- 26-Channel Axial Z & Clock Position Tables (27 mm Acoustic Bb Pitch) ---
// Optical Tone Holes [ch, z_mm, clock_hr]
OPTICAL_HOLES = [
    [2, 141.0,  6.0],  // CH_HOLE_THUMB (Rear backplate)
    [3, 155.0, 12.0],  // CH_HOLE_L1
    [4, 182.0, 12.0],  // CH_HOLE_L2 (+27.0 mm)
    [5, 209.0, 12.0],  // CH_HOLE_L3 (+27.0 mm)
    [6, 298.0, 12.0],  // CH_HOLE_R1 (89 mm LH-to-RH reach)
    [7, 325.0, 12.0],  // CH_HOLE_R2 (+27.0 mm)
    [8, 352.0, 12.0]   // CH_HOLE_R3 (+27.0 mm)
];

// Single-Mount Hall Keys [ch, z_mm, clock_hr, tail_len, spring_len, paddle_w, paddle_l, dir]
SINGLE_HALL_KEYS = [
    [13, 121.0,  6.0, 6.5, 6.0, 8.0, 11.0, -1], // CH_REGISTER (paddle rolls down toward thumb)
    [14, 127.0, 12.0, 6.5, 6.0, 8.5, 10.5, -1], // CH_THROAT_A (teardrop above L1)
    [15, 133.0,  9.5, 6.5, 6.0, 8.0, 10.0,  1], // CH_THROAT_GS (LH index side knuckle)
    [16, 195.5, 10.5, 6.0, 5.5, 5.8,  9.5,  1], // CH_SLIVER_L (between L2 & L3)
    [17, 311.5,  1.5, 6.0, 5.5, 5.8,  9.5,  1]  // CH_SLIVER_R (between R1 & R2)
];

// Compact Staggered 2x2 Carrier Plate Anchors [z_center, clock_hr, plate_len, plate_w]
PLATE_TRILLS   = [249.0,  3.0, 48.0, 25.0];  // Ch 9..12  (10 mm touch pitch: Z 234, 244, 254, 264)
PLATE_LH_PINKY = [251.0, 10.0, 52.0, 24.0];  // Ch 18..21 (2x2 cluster: Z 225..277)
PLATE_RH_PINKY = [380.0,  2.0, 52.0, 24.0];  // Ch 22..25 (2x2 cluster: Z 354..406, clears flare)

// Clamshell M2 Seam Screw Locations (clear of Mux A/B & ESP32-S3)
UPPER_SEAM_ZS    = [82.0, 152.0, 224.0, 272.0];
LOWER_GRIP_ZS    = [300.0, 378.0];
LOWER_POD_ZS     = [431.0, 502.5];
SEAM_SCREW_X     = 9.5;   // Fits cleanly inside 28 mm grip OD
POD_SEAM_SCREW_X = 14.5;  // Fits cleanly inside 38 mm pod OD
