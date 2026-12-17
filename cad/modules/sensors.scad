include <../params.scad>

// Recessed QRE1113GR optical tone-hole cutout.
// Local origin at outer body surface (Y = BODY_R), +Y radially outward.
module qre1113_well_cutout(well_depth = QRE_WELL_DEPTH) {
    rotate([-90, 0, 0]) {
        // Chamfered fingertip dish at outer surface
        translate([0, 0, -1.3])
            cylinder(h = 1.5, d1 = QRE_APERTURE_D, d2 = QRE_FINGER_D);
        // Matte-black recessed optical well
        translate([0, 0, -well_depth])
            cylinder(h = well_depth + EPS, d = QRE_APERTURE_D);
        // Rectangular SMD chip seat directly beneath aperture
        translate([-QRE_W / 2, -QRE_L / 2, -(well_depth + QRE_H)])
            cube([QRE_W, QRE_L, QRE_H + EPS]);
        // Wire pass-through slot into internal electronics cavity
        translate([-2.0, -2.2, -(well_depth + QRE_H + 5.0)])
            cube([4.0, 4.4, 5.2]);
    }
}

// SS49E TO-92 pocket cutout (flat sensing face beneath cover_skin at Z = 0).
// Cuts downward into -Z; leads exit downward through slot.
module ss49e_pocket_cutout(cover_skin = 0.45) {
    translate([-SS49E_W / 2, -SS49E_H / 2, -(cover_skin + SS49E_D + 1.2)])
        cube([SS49E_W, SS49E_H, SS49E_D + 1.2]);
    translate([-SS49E_W / 2, -1.0, -(cover_skin + SS49E_D + 4.5)])
        cube([SS49E_W, 2.0, 3.6]);
}

// M2x3 mm brass heat-set insert pocket (cuts along -Z from Z = 0)
module m2_insert_hole(depth = M2_INSERT_H) {
    translate([0, 0, -depth])
        cylinder(h = depth + EPS, d = M2_INSERT_D);
}

// M2 clearance hole with optional socket-head counterbore
module m2_clearance_hole(len = 8.0, counterbore = true) {
    translate([0, 0, -len])
        cylinder(h = len + EPS, d = M2_CLEAR_D);
    if (counterbore) {
        translate([0, 0, -M2_HEAD_H])
            cylinder(h = M2_HEAD_H + EPS, d = M2_HEAD_D);
    }
}

// Sculpted external mounting saddle boss for bolting wide 2x2 plates onto the 28 mm tube
// without thinning the internal Mux cavity wall.
module plate_mounting_saddle(plate_len, plate_w, pad_proud = 2.2) {
    hull() {
        translate([-plate_w / 2 - 1.0, -3.5, -plate_len / 2 - 1.5])
            cube([plate_w + 2.0, 1.5, plate_len + 3.0]);
        translate([-plate_w / 2 - 0.6, pad_proud - 0.5, -plate_len / 2 - 0.6])
            cube([plate_w + 1.2, 0.5, plate_len + 1.2]);
    }
}

// Recessed seat + wire window + 2x M2 heat-set insert holes cut into plate_mounting_saddle()
module plate_seat_cutout(plate_len, plate_w, pad_proud = 2.2, seat_depth = 1.6) {
    seat_y = pad_proud - seat_depth;
    // Recessed rectangular pocket for carrier plate
    translate([-plate_w / 2 - 0.25, seat_y, -plate_len / 2 - 0.25])
        cube([plate_w + 0.5, seat_depth + 4.0, plate_len + 0.5]);

    // Center wiring window into body cavity (fits 6-pin JST-SH pigtail)
    translate([-4.0, seat_y - 6.5, -6.5])
        cube([8.0, 7.0, 13.0]);

    // Top and bottom M2 heat-set insert pockets (inset 2.5 mm from plate ends)
    for (sz = [-1, 1]) {
        translate([0, seat_y, sz * (plate_len / 2 - 2.5)])
            rotate([-90, 0, 0])
                m2_insert_hole(M2_INSERT_H);
    }
}

// Printable PCB standoff posts for CD74HC4067 Mux A/B
module pcb_standoffs(dx, dz, post_h = 2.5) {
    for (sx = [-1, 1], sz = [-1, 1]) {
        translate([sx * dx / 2, 0, sz * dz / 2])
            rotate([-90, 0, 0])
                difference() {
                    cylinder(h = post_h, d = 4.2);
                    translate([0, 0, -EPS])
                        cylinder(h = post_h + 2 * EPS, d = 1.85);
                }
    }
}
