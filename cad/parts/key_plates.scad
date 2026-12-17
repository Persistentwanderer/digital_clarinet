include <../params.scad>
use <../modules/sensors.scad>
use <../modules/rocker_key.scad>

// Generic compact 4-key carrier plate.
// key_specs entry:
// [px, py, rot_z, tail_len, spring_len, paddle_x, paddle_y, paddle_l, paddle_w, tier_z, dir]
module compact_four_key_plate(plate_len, plate_w, key_specs, include_levers = false) {
    thick = 3.2;
    difference() {
        union() {
            // Base plate (X along bore, Y tangential)
            translate([-plate_len / 2, -plate_w / 2, 0])
                cube([plate_len, plate_w, thick]);

            // Four uniform rocker cradles
            for (k = key_specs) {
                translate([k[0], k[1], thick])
                    rotate([0, 0, k[2]])
                        rocker_cradle(tail_len = k[3], dir = k[10]);
            }
        }

        // Spring & SS49E Hall pockets under each rocker
        for (k = key_specs) {
            translate([k[0], k[1], thick])
                rotate([0, 0, k[2]])
                    rocker_plate_cutouts(tail_len = k[3], spring_len = k[4], dir = k[10]);
        }

        // Underside 30AWG bus channel feeding center JST-SH exit
        translate([-(plate_len / 2 - 5.5), -2.2, -EPS])
            cube([plate_len - 11.0, 4.4, 1.3]);

        // Two M2 mounting holes matching plate_seat_cutout() (inset 2.5 mm from ends)
        for (sx = [-1, 1]) {
            translate([sx * (plate_len / 2 - 2.5), 0, thick + EPS])
                m2_clearance_hole(len = thick + 1.0, counterbore = false);
        }
    }

    if (include_levers) {
        for (k = key_specs) {
            color("LightSteelBlue")
            translate([k[0], k[1], thick])
                rotate([0, 0, k[2]])
                    rocker_lever(
                        tail_len   = k[3],
                        spring_len = k[4],
                        paddle_x   = k[5],
                        paddle_y   = k[6],
                        paddle_l   = k[7],
                        paddle_w   = k[8],
                        tier_z     = k[9],
                        dir        = k[10]
                    );
        }
    }
}

// -----------------------------------------------------------------------------
// 1. COMPACT RH SIDE TRILL PLATE (48 x 25 mm) — 10.0 mm Inline Touch Pitch
//    rot_z = 90: levers rock tangentially (+Y toward RH index edge, -Y magnet zigzag).
//    Magnets sit at [+15,-5.5], [+5,-9.5], [-5,-5.5], [-15,-9.5] (>=10.8 mm apart).
// -----------------------------------------------------------------------------
TRILL_SPECS = [
    // px,    py,  rot, tail, spr, pad_x, pad_y, pad_l, pad_w, tier_z, dir
    [ 15.0,  0.5,  90,  6.0, 5.0,   7.2,   0.0,   5.5,   7.8,   0.0,   1], // CH_TRILL_1 (top)
    [  5.0, -1.5,  90,  8.0, 6.5,   9.2,   0.0,   5.5,   7.8,   0.6,   1], // CH_TRILL_2
    [ -5.0,  0.5,  90,  6.0, 5.0,   7.2,   0.0,   5.5,   7.8,   0.0,   1], // CH_TRILL_3
    [-15.0, -1.5,  90,  8.0, 6.5,   9.5,   0.0,   6.0,   8.0,   0.6,   1]  // CH_TRILL_4 (bottom Eb/Bb)
];
module rh_trill_plate(include_levers = false) {
    compact_four_key_plate(PLATE_TRILLS[2], PLATE_TRILLS[3], TRILL_SPECS, include_levers);
}

// -----------------------------------------------------------------------------
// 2. COMPACT 2x2 OVERLAPPING LH PINKY PLATE (52 x 24 mm)
//    rot_z = 0: 2 columns (Y = +/-5.5 mm) x 2 opposing rows (magnets outward >=11.3 mm apart).
//    4 spatulas converge into a tight 21 x 16 mm tiered 2x2 pinky cluster.
// -----------------------------------------------------------------------------
LH_PINKY_SPECS = [
    // px,    py,  rot, tail, spr, pad_x, pad_y, pad_l, pad_w, tier_z, dir
    [ 12.0, -5.5,   0,  6.5, 5.5,   6.0,   1.3,   8.8,   7.4,   2.4,  -1], // CH_LP_GS_DS (upper-inner, raised)
    [  9.5,  5.5,   0,  6.5, 5.5,   6.0,  -1.3,   8.8,   7.4,   0.0,  -1], // CH_LP_F_C   (upper-outer, home)
    [ -9.5, -5.5,   0,  6.5, 5.5,   6.0,   1.3,   8.8,   7.4,   0.0,   1], // CH_LP_E_B   (lower-inner, home)
    [-12.0,  5.5,   0,  6.5, 5.5,   6.0,  -1.3,   8.8,   7.4,   2.4,   1]  // CH_LP_FS_CS (lower-outer, raised)
];
module lh_pinky_plate(include_levers = false) {
    compact_four_key_plate(PLATE_LH_PINKY[2], PLATE_LH_PINKY[3], LH_PINKY_SPECS, include_levers);
}

// -----------------------------------------------------------------------------
// 3. COMPACT 2x2 OVERLAPPING RH PINKY PLATE (52 x 24 mm) — Mirrored Ergonomics
// -----------------------------------------------------------------------------
RH_PINKY_SPECS = [
    // px,    py,  rot, tail, spr, pad_x, pad_y, pad_l, pad_w, tier_z, dir
    [ 12.0,  5.5,   0,  6.5, 5.5,   6.0,  -1.3,   8.8,   7.4,   2.4,  -1], // CH_RP_GS_DS (upper-outer, raised)
    [  9.5, -5.5,   0,  6.5, 5.5,   6.0,   1.3,   8.8,   7.4,   0.0,  -1], // CH_RP_F_C   (upper-inner, home)
    [ -9.5,  5.5,   0,  6.5, 5.5,   6.0,  -1.3,   8.8,   7.4,   0.0,   1], // CH_RP_E_B   (lower-outer, home)
    [-12.0, -5.5,   0,  6.5, 5.5,   6.0,   1.3,   8.8,   7.4,   2.4,   1]  // CH_RP_FS_CS (lower-inner, raised)
];
module rh_pinky_plate(include_levers = false) {
    compact_four_key_plate(PLATE_RH_PINKY[2], PLATE_RH_PINKY[3], RH_PINKY_SPECS, include_levers);
}

// Printable flat bed of all 17 custom levers (oriented on-side for layer strength)
module all_rocker_levers_print_plate() {
    // Row 0: 4 RH Trill levers
    for (i = [0 : 3]) {
        k = TRILL_SPECS[i];
        translate([i * 26, 0, 4.0])
            rotate([90, 0, 0])
                rocker_lever(k[3], k[4], k[5], k[6], k[7], k[8], k[9], 1);
    }
    // Row 1: 4 LH Pinky levers
    for (i = [0 : 3]) {
        k = LH_PINKY_SPECS[i];
        translate([i * 26, 26, 4.0])
            rotate([90, 0, 0])
                rocker_lever(k[3], k[4], k[5], k[6], k[7], k[8], k[9], 1);
    }
    // Row 2: 4 RH Pinky levers
    for (i = [0 : 3]) {
        k = RH_PINKY_SPECS[i];
        translate([i * 26, 52, 4.0])
            rotate([90, 0, 0])
                rocker_lever(k[3], k[4], k[5], k[6], k[7], k[8], k[9], 1);
    }
    // Row 3: 5 Single-mount levers (Register, Throat A, Throat G#, Sliver L, Sliver R)
    for (i = [0 : len(SINGLE_HALL_KEYS) - 1]) {
        k = SINGLE_HALL_KEYS[i];
        translate([i * 26, 78, 4.0])
            rotate([90, 0, 0])
                rocker_lever(k[3], k[4], k[4] + 2.5, 0.0, k[6], k[5], 0.0, 1);
    }
}

// Standalone preview
rh_trill_plate(include_levers = true);
translate([0, 32, 0]) lh_pinky_plate(include_levers = true);
translate([0, 64, 0]) rh_pinky_plate(include_levers = true);
