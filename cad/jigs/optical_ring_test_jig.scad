// ============================================================================
// Electronic Clarinet - Concentric QRE1113 Optical Well + Hinged Ring Key Jig
// ============================================================================
// Hardware matched to BOM:
//   - QRE1113GR bare SMD optical sensor (3.6 x 2.9 x 1.7 mm, 4.8 mm lead span)
//   - SS49E linear Hall sensor (flat TO-92: 4.1 x 3.0 x 1.6 mm)
//   - 2x1 mm N52 disc magnet (flush-glued in lever tail)
//   - 2.0 mm x 16-20 mm stainless steel dowel pin (reamed with 2.0 mm H7 reamer)
//   - 3.0 mm OD x 6-8 mm L micro compression spring (0.25 or 0.30 mm wire)
//   - 0.5 mm & 1.0 mm 3M-backed silicone damping pads
//   - 2x M2x3 mm brass heat-set inserts + 2x M2x6 mm screws (for swappable sled)
//
// PRINT MATERIAL: Matte Black PLA+ or PETG (prevents internal IR reflections).
// PRINT SUPPORTS: None required when using render_mode = "print_plate".
// ============================================================================

$fn = 64;

/* [Render & Inspection Controls] */
// "assembly" = live preview, "print_plate" = zero-support bed layout, or single STL
render_mode = "assembly"; // [assembly, print_plate, base, ring_key, qre_sled]

// Simulate ring depression in "assembly" mode (0.0 = rest/up, 1.0 = pressed/down)
key_press = 0.0; // [0.0:0.05:1.0]

// Slice the assembly in half along Y=0 to inspect internal pockets & clearances
cross_section = false;

/* [Optical Well Tuning (Reprint ONLY "qre_sled" to test depths)] */
// Distance from top of matte-black chimney rim down to QRE1113GR emitting face
optical_well_depth = 2.5; // [1.8:0.1:4.5]

// Optical bore ID (5.2 mm lets pre-wired 4.8 mm QRE1113GR drop onto exact shelf)
optical_bore_d = 5.2;

/* [Key Feel & Damping Pads] */
ring_travel    = 2.0;  // Vertical stroke at center of tone hole (mm)
silicone_dn_t  = 1.0;  // Down-stop 3M silicone pad thickness under ring rim (mm)
silicone_up_t  = 0.5;  // Up-stop 3M silicone pad thickness under tail above SS49E (mm)

/* [Printer Tolerance & Hardware Fit] */
clevis_pin_d   = 1.85; // Undersized for 2.0 mm dowel press-fit / light H7 ream
lever_pin_d    = 1.95; // Ream cleanly to 2.00 mm H7 for smooth zero-slop pivot
insert_hole_d  = 3.2;  // Hole ID for M2 x 3 mm brass heat-set inserts
insert_depth   = 4.5;
magnet_d       = 2.25; // Clearance for 2x1 mm N52 disc magnet
magnet_depth   = 1.15;
spring_bore_d  = 3.5;  // Clearance for 3.0 mm OD micro compression spring
spring_depth   = 3.5;  // Pocket depth below deck (gives ~1.2 mm preload on 7 mm spring)
xy_clear       = 0.20; // General FDM XY slip-fit clearance

/* [Core Dimensions (Derived - Do Not Edit Unless Redesigning)] */
base_x_min     = -11.5;
base_x_max     = 29.0;
base_y_half    = 13.0;
deck_z         = 14.0;

chimney_od     = 7.6;
chimney_top_z  = deck_z + silicone_dn_t + 2.4 + 0.1; // 17.5 mm (0.1 mm proud when pressed)
ring_id        = 9.6;   // 1.0 mm radial gap around 7.6 mm chimney OD
ring_od        = 14.0;

pivot_x        = 14.5;
pivot_z        = deck_z + silicone_dn_t + (ring_travel / 2.0) + 0.2; // 16.2 mm
spring_x       = 9.5;
tail_x         = 23.5;

lever_w        = 7.4;
clevis_gap     = 0.4;
clevis_wall    = 3.4;

theta_half     = atan((ring_travel / 2.0) / pivot_x); // ~3.95 deg
current_angle  = theta_half * (1.0 - 2.0 * key_press);

// Tail underside height at rest (+theta_half) sets up-stop pedestal height
tail_r         = tail_x - pivot_x;
tail_bot_rest  = pivot_z - tail_r * sin(theta_half) - 0.4 * cos(theta_half);
upstop_ped_z   = tail_bot_rest - silicone_up_t;

// SS49E horizontal slot directly under up-stop pedestal (0.6 mm roof)
ss49e_roof     = 0.6;
ss49e_slot_h   = 1.9;  // 1.6 mm body + 0.3 mm Z clearance
ss49e_slot_w   = 4.4;  // 4.1 mm body + 0.3 mm Y clearance
ss49e_slot_bot = upstop_ped_z - ss49e_roof - ss49e_slot_h;

// QRE1113GR pocket parameters inside qre_sled
qre_len        = 5.1;  // 4.8 mm gull-wing span + 0.3 mm
qre_wid        = 3.2;  // 2.9 mm body width + 0.3 mm
qre_h          = 1.7;
sled_flange_t  = 2.4;
sled_y_mount   = 9.0;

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
// PART 1: BASE BLOCK (Prints upright on Z=0, zero supports)
// ============================================================================
module base_block() {
    difference() {
        union() {
            // Main rectangular clarinet-section test block
            rounded_rect(base_x_min, base_x_max, -base_y_half, base_y_half, deck_z, r=2.0);

            // Up-stop pedestal above SS49E slot (extends to right edge for clean bridge)
            if (upstop_ped_z > deck_z) {
                translate([19.8, -5.0, deck_z - 0.5])
                    cube([base_x_max - 19.8, 10.0, (upstop_ped_z - deck_z) + 0.5]);
            }

            // Twin hinge clevis towers flanking the ring key knuckle
            for (s = [-1, 1]) {
                y_inner = s * (lever_w / 2.0 + clevis_gap);
                y_start = (s < 0) ? (y_inner - clevis_wall) : y_inner;
                translate([pivot_x, y_start, 0]) {
                    hull() {
                        translate([-3.0, 0, deck_z - 1.0])
                            cube([6.0, clevis_wall, 1.0]);
                        translate([0, 0, pivot_z])
                            rotate([-90, 0, 0])
                                cylinder(r=2.8, h=clevis_wall);
                    }
                }
            }
        }

        // 1. Straight-through slip bore for removable matte-black QRE chimney
        translate([0, 0, -1])
            cylinder(d=chimney_od + 2 * xy_clear, h=deck_z + 3);

        // 2. Bottom flush recess for qre_sled flange (anti-rotation indexed)
        translate([-5.2, -11.7, -0.1])
            cube([10.4, 23.4, sled_flange_t + 0.2]);

        // 3. Bottom wire-exit trough (routes QRE wires out left side so block sits flat)
        translate([base_x_min - 1, -2.0, -0.1])
            cube([-base_x_min + 1.5, 4.0, 2.2]);

        // 4. Two M2x3 brass heat-set insert holes for bolting qre_sled
        for (s = [-1, 1]) {
            translate([0, s * sled_y_mount, sled_flange_t - 0.1])
                cylinder(d=insert_hole_d, h=insert_depth + 0.2);
        }

        // 5. Return spring pocket under lever arm
        translate([spring_x, 0, deck_z - spring_depth])
            cylinder(d=spring_bore_d, h=spring_depth + 1.0);

        // 6. Hinge knuckle clearance trough in deck between clevis towers
        translate([pivot_x - 3.6, -(lever_w / 2.0 + clevis_gap), deck_z - 2.0])
            cube([7.2, lever_w + 2 * clevis_gap, 3.0]);

        // 7. Horizontal 2.0 mm axle bore through both clevis towers
        translate([pivot_x, -base_y_half - 1, pivot_z])
            rotate([-90, 0, 0])
                cylinder(d=clevis_pin_d, h=2 * base_y_half + 2);

        // 8. Horizontal slide-in SS49E TO-92 slot from right edge (X = +29.0 -> 21.0)
        //    Insert SS49E with marked/chamfered sensitive face pointing UP!
        translate([21.0, -ss49e_slot_w / 2.0, ss49e_slot_bot])
            cube([base_x_max - 20.5, ss49e_slot_w, ss49e_slot_h]);

        // 9. Shallow debossed alignment guide for 1.0 mm silicone down-stop pad
        translate([-5.9 - 1.8, -2.0, deck_z - 0.25])
            cube([3.6, 4.0, 0.4]);
    }
}

// ============================================================================
// PART 2: HINGED RING KEY (Flat top at local Z=+2.2 -> print upside-down, 0 supports)
// ============================================================================
module ring_key() {
    difference() {
        union() {
            // Concentric tone-hole ring centered at X = -pivot_x
            translate([-pivot_x, 0, -0.2])
                cylinder(d=ring_od, h=2.4);

            // Connecting arm from ring to hinge knuckle
            translate([-pivot_x + ring_od / 2.0 - 1.8, -lever_w / 2.0, -0.2])
                cube([pivot_x - ring_od / 2.0 + 1.8, lever_w, 2.4]);

            // Hinge knuckle (flat top flush at Z=+2.2, rounded bottom at Z=-2.4)
            hull() {
                rotate([-90, 0, 0])
                    translate([0, 0, -lever_w / 2.0])
                        cylinder(r=2.4, h=lever_w);
                translate([-2.4, -lever_w / 2.0, 1.2])
                    cube([4.8, lever_w, 1.0]);
            }

            // Sensor tail extending past pivot (carries 2x1 mm N52 magnet)
            translate([0, -lever_w / 2.0, -0.4])
                cube([tail_r + 2.8, lever_w, 2.6]);

            // Tiny centering stub on arm underside to keep 3 mm spring centered
            translate([spring_x - pivot_x, 0, -1.3])
                cylinder(d1=1.8, d2=2.2, h=1.2);
        }

        // Open center of ring (clears stationary matte-black optical chimney)
        translate([-pivot_x, 0, -1.0])
            cylinder(d=ring_id, h=4.0);

        // Axle bore (print upside-down, then hand-ream to 2.00 mm H7)
        rotate([-90, 0, 0])
            translate([0, 0, -lever_w / 2.0 - 1.0])
                cylinder(d=lever_pin_d, h=lever_w + 2.0);

        // Flush pocket for 2x1 mm N52 magnet on underside of tail
        translate([tail_r, 0, -0.45])
            cylinder(d=magnet_d, h=magnet_depth + 0.05);
    }
}

// ============================================================================
// PART 3: REMOVABLE QRE1113GR OPTICAL CHIMNEY SLED (Prints upright, 0 supports)
// ============================================================================
module qre_sled() {
    qre_floor_z = chimney_top_z - optical_well_depth - qre_h;

    difference() {
        union() {
            // Bottom mounting flange (indexes into base_block underside)
            rounded_rect(-4.9, 4.9, -11.4, 11.4, sled_flange_t, r=1.2);

            // Stationary matte-black optical chimney rising through base_block
            cylinder(d=chimney_od, h=chimney_top_z);
        }

        // 1. Upper optical aperture down to QRE1113GR emitting face
        translate([0, 0, qre_floor_z + qre_h - 0.05])
            cylinder(d=optical_bore_d, h=optical_well_depth + 0.5);

        // 2. Comfortable 0.45 mm top rim bevel for fingertip sealing
        translate([0, 0, chimney_top_z - 0.45])
            cylinder(d1=optical_bore_d, d2=optical_bore_d + 0.9, h=0.55);

        // 3. Rectangular alignment pocket for QRE1113GR (drops in from top onto shelf)
        //    Orient 4.8 mm lead span along Y so wires drop cleanly into bottom slot
        translate([-qre_wid / 2.0, -qre_len / 2.0, qre_floor_z])
            cube([qre_wid, qre_len, qre_h + 0.3]);

        // 4. Vertical wire pass-through channel from sensor shelf out bottom (Z=0)
        translate([-1.3, -1.9, -0.5])
            cube([2.6, 3.8, qre_floor_z + 0.6]);

        // 5. Bottom wire routing channel out -X edge (aligns with base_block trough)
        translate([-5.5, -1.6, -0.1])
            cube([6.5, 3.2, 1.5]);

        // 6. M2 clearance screw holes at Y = +/-9.0 mm
        for (s = [-1, 1]) {
            translate([0, s * sled_y_mount, -0.5])
                cylinder(d=2.4, h=sled_flange_t + 1.0);
        }
    }
}

// ============================================================================
// RENDER DISPATCH
// ============================================================================
module full_assembly() {
    color("#2b2b2b") base_block();
    color("#1a1a1a") qre_sled();

    // Hinged ring key rotated around pivot axle
    color("#4a4a4a")
        translate([pivot_x, 0, pivot_z])
            rotate([0, current_angle, 0])
                ring_key();

    // Non-printable reference hardware ghosts (visual verification only)
    %union() {
        // 2x1 mm N52 magnet inside tail
        translate([pivot_x, 0, pivot_z])
            rotate([0, current_angle, 0])
                translate([tail_r, 0, -0.4])
                    cylinder(d=2.0, h=1.0);
        // 2.0 mm stainless dowel pin
        translate([pivot_x, -9.0, pivot_z])
            rotate([-90, 0, 0])
                cylinder(d=2.0, h=18.0);
        // QRE1113GR sensor body
        translate([-1.45, -1.8, chimney_top_z - optical_well_depth - qre_h])
            cube([2.9, 3.6, qre_h]);
        // SS49E TO-92 sensor body
        translate([21.5, -2.05, ss49e_slot_bot + 0.15])
            cube([3.0, 4.1, 1.6]);
    }
}

if (render_mode == "assembly") {
    if (cross_section) {
        difference() {
            full_assembly();
            translate([-30, -30, -5]) cube([80, 30, 35]);
        }
    } else {
        full_assembly();
    }
} else if (render_mode == "print_plate") {
    // 1. Base block upright
    base_block();
    // 2. Ring key flipped upside-down (flat top face sits on Z=0, zero supports)
    translate([pivot_x, 26, 2.2])
        rotate([180, 0, 0])
            ring_key();
    // 3. QRE optical sled upright beside base
    translate([-24, 0, 0])
        qre_sled();
} else if (render_mode == "base") {
    base_block();
} else if (render_mode == "ring_key") {
    translate([0, 0, 2.2]) rotate([180, 0, 0]) ring_key();
} else if (render_mode == "qre_sled") {
    qre_sled();
}