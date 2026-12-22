// ============================================================================
// Electronic Clarinet - Jig 3: 4-Key Stacked RH Side Trill Carrier Plate
// ============================================================================
// Hardware matched to BOM:
//   - 4x SS49E linear Hall sensors (flat TO-92: 4.1 x 3.0 x 1.6 mm)
//   - 4x 2x1 mm N52 disc magnets (flush-glued in lever tails)
//   - 2x 2.0 mm x 25 mm 304 stainless steel dowel pins (one per key pair)
//   - 4x 3.0 mm OD x 6-8 mm L micro compression springs (0.25 or 0.30 mm wire)
//   - 1.0 mm silicone down-stop strip (front) + 0.5 mm up-stop strip (tail)
//   - 4x M2 x 6/8 mm socket-cap screws (bolts to bench block or clarinet side)
//   - 1x 6-pin JST-SH pigtail (3V3_ANA, Trill 1-4, GND) via bottom wire trough
//
// PRINT SUPPORTS: None required when using render_mode = "print_plate".
// ============================================================================

$fn = 64;

/* [Render & Inspection Controls] */
// "assembly" = live preview, "print_plate" = zero-support bed layout, or single STL
render_mode = "assembly"; // [assembly, print_plate, plate, keys_only]

// Simulate depressing individual trill keys (0.0 = rest/up, 1.0 = pressed/down)
press_trill_1 = 0.0; // [0.0:0.05:1.0]
press_trill_2 = 0.35; // [0.0:0.05:1.0]
press_trill_3 = 0.0; // [0.0:0.05:1.0]
press_trill_4 = 1.0; // [0.0:0.05:1.0]

// Slice through Key 2 (Y = -6 mm) in "assembly" mode to inspect clearances
cross_section = false;

/* [Ergonomics & Key Feel] */
key_pitch          = 12.0; // Center-to-center spacing along clarinet bore (mm)
lever_w            = 7.6;  // Trill spatula width along bore (4.4 mm finger gap)
finger_travel      = 2.2;  // Vertical stroke at paddle landing point (mm)
silicone_dn_t      = 1.0;  // Front down-stop 3M silicone strip thickness (mm)
silicone_up_t      = 0.5;  // Rear up-stop 3M silicone strip above SS49E (mm)
enable_tactile_rib = true; // Subtle tactile ridge on Keys 2 & 4 for blind indexing

/* [Printer Tolerance & Hardware Fit] */
clevis_pin_d  = 1.85; // Light press-fit / H7 finish ream for 2.0 mm dowel pin
lever_pin_d   = 1.95; // Hand-ream cleanly to 2.00 mm H7 for zero-slop pivot
clevis_gap    = 0.40; // Side clearance per side of each lever knuckle
magnet_d      = 2.25; // Pocket ID for 2x1 mm N52 magnet
magnet_depth  = 1.15; // Pocket depth
spring_bore_d = 3.5;  // Pocket ID for 3.0 mm OD micro compression spring
spring_depth  = 3.2;  // Pocket depth below deck (~1.2 mm preload on 7 mm spring)

/* [Plate & Kinematic Geometry (Derived)] */
plate_x_min   = -13.5;
plate_x_max   = 14.5;  // 28.0 mm total width (matches stepped rectangular side)
plate_y_half  = 33.5;  // 67.0 mm total length (includes M2 end mounting tabs)
deck_z        = 9.0;

pivot_x       = 1.0;
downstop_x    = -11.0; // Local x = -12.0 from pivot
spring_x      = -4.2;  // Local x = -5.2 from pivot
tail_x        = 9.5;   // Local x = +8.5 from pivot

r_downstop    = pivot_x - downstop_x; // 12.0 mm
r_spring      = pivot_x - spring_x;   // 5.2 mm
r_tail        = tail_x - pivot_x;     // 8.5 mm

theta_half    = atan((finger_travel / 2.0) / 11.0); // ~5.71 deg
pivot_z       = deck_z + silicone_dn_t + r_downstop * sin(theta_half) + 0.5 * cos(theta_half);

// Up-stop pedestal under magnet center at rest (+theta_half)
tail_bot_rest = pivot_z - r_tail * sin(theta_half) - 0.5 * cos(theta_half);
upstop_ped_z  = tail_bot_rest - silicone_up_t;

// Horizontal SS49E slot under up-stop pedestal (0.6 mm roof above marked face)
ss49e_roof     = 0.6;
ss49e_slot_h   = 1.9;  // 1.6 mm TO-92 thickness + 0.3 mm clearance
ss49e_slot_w   = 4.4;  // 4.1 mm TO-92 width + 0.3 mm clearance
ss49e_slot_bot = upstop_ped_z - ss49e_roof - ss49e_slot_h;

// Clevis rail layout for 4 keys + 2x 25 mm dowel pins
slot_w        = lever_w + 2 * clevis_gap; // 8.4 mm
inner_wall    = key_pitch - slot_w;       // 3.6 mm
outer_wall    = 3.2;
clevis_y_half = (inner_wall / 2.0) + 2 * slot_w + inner_wall + outer_wall; // 25.4 mm

key_ys        = [-1.5 * key_pitch, -0.5 * key_pitch, 0.5 * key_pitch, 1.5 * key_pitch];
press_states  = [press_trill_1, press_trill_2, press_trill_3, press_trill_4];

// ============================================================================
// UTILITY MODULES
// ============================================================================
module rounded_rect(x1, x2, y1, y2, h, r=2.0) {
    hull() {
        for (x = [x1 + r, x2 - r], y = [y1 + r, y2 - r]) {
            translate([x, y, 0]) cylinder(r=r, h=h);
        }
    }
}

// ============================================================================
// PART 1: 4-KEY CARRIER PLATE (Prints upright on Z=0, zero supports)
// ============================================================================
module carrier_plate() {
    difference() {
        union() {
            // Main rectangular modular side plate
            rounded_rect(plate_x_min, plate_x_max, -plate_y_half, plate_y_half, deck_z, r=2.2);

            // Continuous rear up-stop pedestal above all 4 SS49E slots
            if (upstop_ped_z > deck_z) {
                translate([6.2, -clevis_y_half, deck_z - 0.5])
                    cube([plate_x_max - 6.2, 2 * clevis_y_half, (upstop_ped_z - deck_z) + 0.5]);
            }

            // Continuous clevis spine extruded along Y (cut into 4 key bays below)
            translate([pivot_x, -clevis_y_half, 0]) {
                hull() {
                    translate([-2.8, 0, deck_z - 1.0])
                        cube([5.6, 2 * clevis_y_half, 1.0]);
                    translate([0, 0, pivot_z])
                        rotate([-90, 0, 0])
                            cylinder(r=2.5, h=2 * clevis_y_half);
                }
            }
        }

        // 1. Cut 4 lever bays + 1.0 mm deck relief slots under each hinge knuckle
        for (ky = key_ys) {
            translate([pivot_x - 3.4, ky - slot_w / 2.0, deck_z - 1.0])
                cube([6.8, slot_w, 12.0]);
        }

        // 2. Straight-through 2.0 mm axle bore along Y for two 25 mm dowel pins
        translate([pivot_x, -clevis_y_half - 1.0, pivot_z])
            rotate([-90, 0, 0])
                cylinder(d=clevis_pin_d, h=2 * clevis_y_half + 2.0);

        // 3. Four return-spring pockets along X = spring_x
        for (ky = key_ys) {
            translate([spring_x, ky, deck_z - spring_depth])
                cylinder(d=spring_bore_d, h=spring_depth + 1.0);
        }

        // 4. Four horizontal slide-in SS49E pockets from +X rear edge (marked face UP!)
        //    Inner stop at X = 7.6 mm centers the 3.0 mm TO-92 body right under tail_x = 9.5 mm
        for (ky = key_ys) {
            translate([7.6, ky - ss49e_slot_w / 2.0, ss49e_slot_bot])
                cube([plate_x_max - 7.1, ss49e_slot_w, ss49e_slot_h]);

            // Vertical lead-drop pocket at +X behind sensor body -> down to underside wire channel
            translate([11.4, ky - 2.0, -0.2])
                cube([2.2, 4.0, ss49e_slot_bot + 1.2]);
        }

        // 5. Underside lengthwise wire bus trough (routes 3V3_ANA, GND, and 4 signals out +/-Y)
        translate([10.4, -plate_y_half - 1.0, -0.1])
            cube([3.2, 2 * plate_y_half + 2.0, 2.6]);

        // 6. Debossed alignment tracks for 1.0 mm front down-stop & 0.5 mm rear up-stop strips
        translate([downstop_x - 1.8, -clevis_y_half + 1.0, deck_z - 0.25])
            cube([3.6, 2 * clevis_y_half - 2.0, 0.4]);
        translate([tail_x - 1.8, -clevis_y_half + 1.0, upstop_ped_z - 0.25])
            cube([3.6, 2 * clevis_y_half - 2.0, 0.4]);

        // 7. Four M2 counterbored mounting holes (bolts onto clarinet body or bench fixture)
        for (sy = [-1, 1], mx = [-8.5, 8.0]) {
            translate([mx, sy * 29.5, -0.5])
                cylinder(d=2.4, h=deck_z + 1.0);
            translate([mx, sy * 29.5, deck_z - 2.2])
                cylinder(d=4.4, h=2.5);
        }
    }
}

// ============================================================================
// PART 2: TRILL KEY LEVER (Uniform 7.6 mm width -> prints ON ITS SIDE, 0 supports)
// Local origin (0,0,0) = center of 2.0 mm pivot axle.
// ============================================================================
module trill_key_2d_profile(has_rib = false) {
    union() {
        // Sculpted clarinet trill spatula + arm + chamfered contact tips
        polygon(points = [
            [-14.0,  0.4],  // Front tip underside chamfer (keeps contact on silicone strip)
            [-12.6, -0.5],  // Flat front down-stop landing pad (local x = -12.0)
            [ -2.0, -0.5],  // Underside arm to knuckle
            [  2.0, -0.5],  // Knuckle to tail
            [  9.9, -0.5],  // Flat tail underside around magnet center (local x = +8.5)
            [ 11.4,  0.3],  // Rear tip underside chamfer (prevents dragging at rest)
            [ 11.4,  2.0],  // Tail top back corner
            [  2.0,  2.0],  // Tail top to knuckle
            [ -2.2,  2.0],  // Arm top
            [ -5.8,  2.4],  // Smooth ramp up to finger spatula
            [ -8.2,  4.0],  // Raised finger pad shoulder
            [-12.8,  4.2],  // Gently angled ergonomic clarinet spatula crown
            [-14.2,  3.2],  // Rounded front lip
            [-14.4,  1.6]   // Front nose
        ]);

        // Pivot knuckle boss centered at (0, 0)
        circle(r=2.4);

        // Optional low-profile tactile indexing rib on Keys 2 & 4
        if (has_rib) {
            translate([-10.5, 4.15])
                scale([1.4, 0.7])
                    circle(r=0.75);
        }
    }
}

module trill_key(has_rib = false) {
    difference() {
        // Extrude uniform 7.6 mm width along Y (centered at Y=0)
        rotate([90, 0, 0])
            translate([0, 0, -lever_w / 2.0])
                linear_extrude(height = lever_w)
                    trill_key_2d_profile(has_rib = has_rib);

        // Axle bore (prints vertically when side-printed -> ream to 2.00 mm H7)
        rotate([-90, 0, 0])
            translate([0, 0, -lever_w / 2.0 - 1.0])
                cylinder(d=lever_pin_d, h=lever_w + 2.0);

        // Flush pocket for 2x1 mm N52 magnet on underside of tail at local X = +8.5 mm
        translate([r_tail, 0, -0.55])
            cylinder(d=magnet_d, h=magnet_depth + 0.05);
    }
}

// ============================================================================
// RENDER DISPATCH
// ============================================================================
module full_assembly() {
    color("#2b2b2b") carrier_plate();

    for (i = [0 : 3]) {
        ang = theta_half * (1.0 - 2.0 * press_states[i]);
        rib = enable_tactile_rib && (i == 1 || i == 3);
        color(i % 2 == 0 ? "#4c4c4c" : "#3d3d3d")
            translate([pivot_x, key_ys[i], pivot_z])
                rotate([0, ang, 0])
                    trill_key(has_rib = rib);
    }

    // Non-printable reference hardware ghosts (visual verification only)
    %union() {
        // Two 2.0 x 25 mm stainless steel dowel pins from opposite ends
        translate([pivot_x, -clevis_y_half + 0.2, pivot_z])
            rotate([-90, 0, 0]) cylinder(d=2.0, h=25.0);
        translate([pivot_x, clevis_y_half - 25.2, pivot_z])
            rotate([-90, 0, 0]) cylinder(d=2.0, h=25.0);

        // 4x SS49E TO-92 bodies + 4x 2x1 mm tail magnets
        for (i = [0 : 3]) {
            ang = theta_half * (1.0 - 2.0 * press_states[i]);
            translate([8.0, key_ys[i] - 2.05, ss49e_slot_bot + 0.15])
                cube([3.0, 4.1, 1.6]);
            translate([pivot_x, key_ys[i], pivot_z])
                rotate([0, ang, 0])
                    translate([r_tail, 0, -0.5])
                        cylinder(d=2.0, h=1.0);
        }
    }
}

if (render_mode == "assembly") {
    if (cross_section) {
        difference() {
            full_assembly();
            translate([-25, -40, -5]) cube([50, 34, 30]); // Cuts cleanly at Y = -6 (Key 2)
        }
    } else {
        full_assembly();
    }
} else if (render_mode == "print_plate") {
    // 1. Carrier plate flat upright on Z=0
    carrier_plate();

    // 2. All 4 trill keys laid ON THEIR SIDE (zero supports, vertical axle bores!)
    for (i = [0 : 3]) {
        rib = enable_tactile_rib && (i == 1 || i == 3);
        translate([34.0, -24.0 + i * 16.0, lever_w / 2.0])
            rotate([90, 0, 0])
                trill_key(has_rib = rib);
    }
} else if (render_mode == "plate") {
    carrier_plate();
} else if (render_mode == "keys_only") {
    for (i = [0 : 3]) {
        rib = enable_tactile_rib && (i == 1 || i == 3);
        translate([0, -24.0 + i * 16.0, lever_w / 2.0])
            rotate([90, 0, 0])
                trill_key(has_rib = rib);
    }
}