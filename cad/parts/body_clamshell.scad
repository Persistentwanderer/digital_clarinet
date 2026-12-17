include <../params.scad>
use <../modules/sensors.scad>
use <../modules/rocker_key.scad>

// Internal seam screw boss pair positioned along Y = SPLIT_Y
module seam_boss_pair(z_list, screw_x, z_bot, z_top) {
    for (zm = z_list) {
        zw = z_world(zm);
        if (zw > z_bot + 1.5 && zw < z_top - 1.5) {
            for (sx = [-1, 1]) {
                translate([sx * screw_x, SPLIT_Y, zw])
                    rotate([90, 0, 0])
                        cylinder(h = 9.0, d = 5.4, center = true);
            }
        }
    }
}

module seam_screw_cutouts(z_list, screw_x, is_front_shell) {
    for (zm = z_list) {
        zw = z_world(zm);
        for (sx = [-1, 1]) {
            translate([sx * screw_x, SPLIT_Y, zw]) {
                if (is_front_shell) {
                    // Front shell accepts M2x3 mm brass heat-set inserts facing -Y
                    rotate([-90, 0, 0])
                        translate([0, 0, M2_INSERT_H])
                            m2_insert_hole(M2_INSERT_H + 0.4);
                } else {
                    // Rear backplate accepts M2 socket-head screws from outside
                    rotate([90, 0, 0])
                        translate([0, 0, 11.0])
                            m2_clearance_hole(len = 12.0, counterbore = true);
                }
            }
        }
    }
}

// =============================================================================
// SECTION B: SLIM 28 mm UPPER JOINT (Z = 65..282 mm)
// =============================================================================
module upper_joint_full() {
    z_top = z_world(Z_BARREL_END);
    z_bot = z_world(Z_UPPER_END);
    h = z_top - z_bot;
    tenon_od = BODY_OD - 2 * TENON_WALL - TENON_CLEARANCE;
    socket_id = BODY_OD - 2 * TENON_WALL + 0.10;

    difference() {
        union() {
            // Main 28 mm slim body + bottom tenon spigot mating into Lower Joint
            translate([0, 0, z_bot])
                cylinder(h = h, d = BODY_OD);
            translate([0, 0, z_bot - TENON_LEN])
                cylinder(h = TENON_LEN + EPS, d = tenon_od);

            // Sculpted mounting saddles for compact 2x2 Trill & LH Pinky plates
            place_on_body(PLATE_TRILLS[0], PLATE_TRILLS[1])
                plate_mounting_saddle(PLATE_TRILLS[2], PLATE_TRILLS[3], pad_proud = 2.2);
            place_on_body(PLATE_LH_PINKY[0], PLATE_LH_PINKY[1])
                plate_mounting_saddle(PLATE_LH_PINKY[2], PLATE_LH_PINKY[3], pad_proud = 2.2);

            // Single-key rocker cradles directly on Upper Joint
            for (k = SINGLE_HALL_KEYS) {
                if (k[1] >= Z_BARREL_END && k[1] <= Z_UPPER_END) {
                    place_on_body(k[1], k[2], r_offset = -0.6)
                        rotate([-90, 0, 0])
                            rotate([0, 0, 90])
                                rocker_cradle(tail_len = k[3], dir = k[7]);
                }
            }

            // Internal seam screw bosses + Mux A standoffs clipped cleanly inside OD
            intersection() {
                translate([0, 0, z_bot]) cylinder(h = h, d = BODY_OD - 0.3);
                union() {
                    seam_boss_pair(UPPER_SEAM_ZS, SEAM_SCREW_X, z_bot, z_top);
                    translate([0, -6.5, z_world(MUX_A_Z_CENTER)])
                        pcb_standoffs(dx = 14.0, dz = 35.0, post_h = 2.5);
                }
            }
        }

        // Upper tenon socket accepting Barrel
        translate([0, 0, z_top - TENON_LEN])
            cylinder(h = TENON_LEN + EPS, d = socket_id);

        // Internal Mux A & wire-loom spine cavity (19.0 W x 10.0 D -> >=2.49 mm corner wall)
        translate([-MUX_W / 2, -6.5, z_bot + 1.0])
            cube([MUX_W, MUX_H, h - TENON_LEN - 1.0]);

        // Circular wire tunnel through bottom tenon into Lower Joint
        translate([0, -1.5, z_bot - TENON_LEN - EPS])
            cylinder(h = TENON_LEN + 3.0, d = 14.5);

        // Upper Optical Tone Holes (H_THUMB, L1, L2, L3)
        for (h_spec = OPTICAL_HOLES) {
            if (h_spec[1] >= Z_BARREL_END && h_spec[1] <= Z_UPPER_END) {
                place_on_body(h_spec[1], h_spec[2])
                    qre1113_well_cutout();
            }
        }

        // Upper Single-Key Hall & spring pockets (REGISTER, THROAT_A, THROAT_GS, SLIVER_L)
        for (k = SINGLE_HALL_KEYS) {
            if (k[1] >= Z_BARREL_END && k[1] <= Z_UPPER_END) {
                place_on_body(k[1], k[2], r_offset = -0.6)
                    rotate([-90, 0, 0])
                        rotate([0, 0, 90])
                            rocker_plate_cutouts(tail_len = k[3], spring_len = k[4], dir = k[7]);
            }
        }

        // Recessed seats for RH Trill Plate & LH Pinky Plate
        place_on_body(PLATE_TRILLS[0], PLATE_TRILLS[1])
            plate_seat_cutout(PLATE_TRILLS[2], PLATE_TRILLS[3], pad_proud = 2.2, seat_depth = 1.6);
        place_on_body(PLATE_LH_PINKY[0], PLATE_LH_PINKY[1])
            plate_seat_cutout(PLATE_LH_PINKY[2], PLATE_LH_PINKY[3], pad_proud = 2.2, seat_depth = 1.6);
    }
}

module upper_front_shell() {
    difference() {
        intersection() {
            upper_joint_full();
            translate([-30, SPLIT_Y, 0]) cube([60, 40, Z_TOTAL + 10]);
        }
        seam_screw_cutouts(UPPER_SEAM_ZS, SEAM_SCREW_X, is_front_shell = true);
    }
}

module upper_rear_shell() {
    difference() {
        intersection() {
            upper_joint_full();
            translate([-30, -40 + SPLIT_Y, 0]) cube([60, 40, Z_TOTAL + 10]);
        }
        seam_screw_cutouts(UPPER_SEAM_ZS, SEAM_SCREW_X, is_front_shell = false);
    }
}

// =============================================================================
// SECTION C: LOWER JOINT (28 mm Grip Z 282..408 -> Flare -> 38 mm Pod Z 432..515)
// =============================================================================
module lower_outer_profile() {
    z_top       = z_world(Z_UPPER_END);
    z_flare_top = z_world(Z_FLARE_START);
    z_flare_bot = z_world(Z_FLARE_END);
    z_bot       = z_world(Z_LOWER_END);

    // 1. Slim 28 mm right-hand grip section
    translate([0, 0, z_flare_top])
        cylinder(h = z_top - z_flare_top, d = BODY_OD);
    // 2. Smooth 24 mm conical flare (28 mm -> 38 mm)
    translate([0, 0, z_flare_bot])
        cylinder(h = z_flare_top - z_flare_bot + EPS, d1 = POD_OD, d2 = BODY_OD);
    // 3. Lower 38 mm ESP32-S3 electronics pod
    translate([0, 0, z_bot])
        cylinder(h = z_flare_bot - z_bot + EPS, d = POD_OD);
}

module lower_joint_full() {
    z_top        = z_world(Z_UPPER_END);
    z_flare_bot  = z_world(Z_FLARE_END);
    z_bot        = z_world(Z_LOWER_END);
    upper_sock_d = BODY_OD - 2 * TENON_WALL + 0.10;
    cap_sock_d   = POD_OD - 2 * WALL_THICK + 0.10;

    difference() {
        union() {
            lower_outer_profile();

            // Sculpted mounting saddle for compact 2x2 RH Pinky Plate on 28 mm grip
            place_on_body(PLATE_RH_PINKY[0], PLATE_RH_PINKY[1])
                plate_mounting_saddle(PLATE_RH_PINKY[2], PLATE_RH_PINKY[3], pad_proud = 2.2);

            // SLIVER_R single-key cradle on Lower Joint
            for (k = SINGLE_HALL_KEYS) {
                if (k[1] > Z_UPPER_END && k[1] <= Z_LOWER_END) {
                    place_on_body(k[1], k[2], r_offset = -0.6)
                        rotate([-90, 0, 0])
                            rotate([0, 0, 90])
                                rocker_cradle(tail_len = k[3], dir = k[7]);
                }
            }

            // Ergonomic Right-Hand Thumb Rest at 6:00, Z = 342 mm
            place_on_body(342.0, 6.0, r_offset = -1.0)
                hull() {
                    translate([-5.5, 0, -5.0]) cube([11.0, 2.0, 10.0]);
                    translate([-5.0, 10.5, -3.2]) cube([10.0, 3.0, 3.8]);
                }

            // Internal seam screw bosses (grip + pod) & Mux B standoffs
            intersection() {
                lower_outer_profile();
                union() {
                    seam_boss_pair(LOWER_GRIP_ZS, SEAM_SCREW_X, z_flare_bot, z_top);
                    seam_boss_pair(LOWER_POD_ZS, POD_SEAM_SCREW_X, z_bot, z_flare_bot + 10.0);
                    translate([0, -6.5, z_world(MUX_B_Z_CENTER)])
                        pcb_standoffs(dx = 14.0, dz = 35.0, post_h = 2.5);
                }
            }
        }

        // Upper tenon socket accepting Upper Joint
        translate([0, 0, z_top - TENON_LEN])
            cylinder(h = TENON_LEN + EPS, d = upper_sock_d);

        // Lower tenon socket accepting End Cap
        translate([0, 0, z_bot - EPS])
            cylinder(h = CAP_TENON_LEN + EPS, d = cap_sock_d);

        // Slim grip Mux B + MOSFET spine cavity (Z = 294..424)
        translate([-MUX_W / 2, -6.5, z_world(424.0)])
            cube([MUX_W, MUX_H, 424.0 - (Z_UPPER_END + TENON_LEN)]);

        // Wire pass-through tunnel through flare into ESP32 pod
        translate([-8.0, -6.5, z_world(438.0)])
            cube([16.0, 10.0, 18.0]);

        // Widened 38 mm Pod ESP32-S3-DevKitC-1 bay (Z = 435..499; 26.2 W x 14.0 H)
        translate([-ESP32_W / 2, -8.5, z_world(ESP32_Z_CENTER) - ESP32_L / 2])
            cube([ESP32_W, ESP32_H, ESP32_L]);

        // USB-C pass-through channel from ESP32 bay into End Cap
        translate([-7.0, -5.5, z_bot - EPS])
            cube([14.0, 10.0, 18.0]);

        // Lower Optical Tone Holes (R1, R2, R3)
        for (h_spec = OPTICAL_HOLES) {
            if (h_spec[1] > Z_UPPER_END && h_spec[1] <= Z_LOWER_END) {
                place_on_body(h_spec[1], h_spec[2])
                    qre1113_well_cutout();
            }
        }

        // SLIVER_R Hall & spring pockets
        for (k = SINGLE_HALL_KEYS) {
            if (k[1] > Z_UPPER_END && k[1] <= Z_LOWER_END) {
                place_on_body(k[1], k[2], r_offset = -0.6)
                    rotate([-90, 0, 0])
                        rotate([0, 0, 90])
                            rocker_plate_cutouts(tail_len = k[3], spring_len = k[4], dir = k[7]);
            }
        }

        // Recessed seat for compact 2x2 RH Pinky Plate
        place_on_body(PLATE_RH_PINKY[0], PLATE_RH_PINKY[1])
            plate_seat_cutout(PLATE_RH_PINKY[2], PLATE_RH_PINKY[3], pad_proud = 2.2, seat_depth = 1.6);
    }
}

module lower_front_shell() {
    difference() {
        intersection() {
            lower_joint_full();
            translate([-30, SPLIT_Y, 0]) cube([60, 40, Z_TOTAL + 10]);
        }
        seam_screw_cutouts(LOWER_GRIP_ZS, SEAM_SCREW_X, is_front_shell = true);
        seam_screw_cutouts(LOWER_POD_ZS, POD_SEAM_SCREW_X, is_front_shell = true);
    }
}

module lower_rear_shell() {
    difference() {
        intersection() {
            lower_joint_full();
            translate([-30, -40 + SPLIT_Y, 0]) cube([60, 40, Z_TOTAL + 10]);
        }
        seam_screw_cutouts(LOWER_GRIP_ZS, SEAM_SCREW_X, is_front_shell = false);
        seam_screw_cutouts(LOWER_POD_ZS, POD_SEAM_SCREW_X, is_front_shell = false);
    }
}

// =============================================================================
// SECTION D: BELL END CAP (Z = 515..545 mm) — USB-C Exit & Optional LiPo Cavity
// =============================================================================
module end_cap() {
    cap_h = Z_TOTAL - Z_LOWER_END;
    cap_tenon_od = POD_OD - 2 * WALL_THICK - TENON_CLEARANCE;

    difference() {
        union() {
            // Subtle flared bell ring matching 38 mm pod
            cylinder(h = cap_h, d1 = POD_OD + 5.0, d2 = POD_OD);
            translate([0, 0, cap_h - EPS])
                cylinder(h = CAP_TENON_LEN, d = cap_tenon_od);
        }
        translate([0, 0, 4.0])
            cylinder(h = cap_h + CAP_TENON_LEN, d = 24.0);
        // Bottom USB-C plug access cutout (14 x 8 mm)
        translate([-7.0, -4.0, -EPS])
            cube([14.0, 8.0, 6.0]);
    }
}

// Standalone split preview
upper_front_shell();
translate([0, -16, 0]) upper_rear_shell();
lower_front_shell();
translate([0, -16, 0]) lower_rear_shell();
translate([0, 0, -20]) end_cap();
