// ============================================================================
// Electronic Clarinet - Jig 1: Yamaha Bb Mouthpiece Bleed Barrel & Bite Mount
// ============================================================================
// Hardware matched to BOM:
//   - Yamaha 4C (or standard Boehm Bb) clarinet mouthpiece + synthetic reed
//   - XGZP6847A 0-10 kPa 3.3V analog pressure sensor (3.0 mm port, DIP-6)
//   - 3x5 mm food-grade silicone tubing + 3 mm barbed plastic T-junction
//   - SS49E linear Hall sensor (flat TO-92: 4.1 x 3.0 x 1.6 mm)
//   - 3x1 mm N52 neodymium disc magnet (glued on reed vamp below lower lip)
//   - 3x M2x3 mm brass heat-set inserts + 2x M2x6 mm + 1x M2x8 mm screws
//   - 2x small zip ties (or elastic bands) to secure XGZP6847A on rear saddle
//
// PRINT SUPPORTS: None required when using render_mode = "print_plate".
// ============================================================================

$fn = 72;

/* [Render & Inspection Controls] */
// "assembly" = live preview, "print_plate" = zero-support bed layout, or single STL
render_mode = "assembly"; // [assembly, print_plate, barrel, bite_mast, sensor_head, slide_nut, bleed_plugs]

// Preview bite sensor vertical position above barrel rim (0.0 = low, 1.0 = high)
preview_height = 0.65; // [0.0:0.05:1.0]

// Preview bite sensor radial inward slide toward reed (0.0 = retracted, 8.0 = max in)
preview_radial_slide = 4.5; // [0.0:0.5:8.0]

// Slice assembly in half along Y=0 to inspect internal funnel & clearances
cross_section = false;

/* [Mouthpiece Fit & Tubing Tuning] */
// Standard Boehm upper barrel socket is ~22.5 mm; adjust +/-0.15 mm for cork snugness
socket_id       = 22.6;
socket_depth    = 20.5;
barrel_od       = 31.0;

// Bottom female compression bore for 3x5 mm silicone tubing (5.0 mm nominal OD)
tube_socket_id  = 5.05;
tube_grip_id    = 4.70; // Dual annular sealing ridges inside bore
tube_socket_len = 12.0;

/* [Calibrated Bleed Plug Bore Diameters (mm)] */
bleed_tight_d   = 1.8;  // 1 notch - high clarinet/oboe resistance
bleed_nominal_d = 2.2;  // 2 notches - realistic Bb clarinet resistance (recommended start)
bleed_free_d    = 2.6;  // 3 notches - free-blowing / sax-like EWI feel

/* [Hardware Tolerances (M2 Inserts, Screws & SS49E)] */
insert_hole_d   = 3.2;  // Hole ID for M2 x 3 mm brass heat-set inserts
insert_depth    = 4.2;
m2_clear_d      = 2.35; // Clearance hole / slot width for M2 screws
ss49e_w         = 4.4;  // 4.1 mm TO-92 width + 0.3 mm clearance
ss49e_t         = 1.9;  // 1.6 mm TO-92 thickness + 0.3 mm clearance
ss49e_h         = 4.2;  // Depth of pocket from underside (3.0 mm body + lead bend)
ss49e_front_w   = 0.6;  // Thin front protective wall between SS49E face and magnet

/* [Derived Structural Dimensions] */
funnel_h        = 9.5;  // 42.7 deg internal cone (5.05 -> 22.6 mm, 0 supports)
barrel_h        = tube_socket_len + funnel_h + socket_depth; // 42.0 mm

// Front mounting rib (+X reed side, Y = 0..6 mm)
rib_y_face      = 6.0;
rib_x_max       = 25.0;
mast_bolt_x     = 20.5;
mast_bolt_z1    = 26.0;
mast_bolt_z2    = 36.0;

// Vertical bite mast (Y = 6.0..8.8 mm)
mast_t          = 2.8;
mast_x_min      = 17.0;
mast_x_max      = 25.5;
mast_z_bot      = 20.0;
mast_z_top      = barrel_h + 53.0; // 95.0 mm
mast_slot_x     = 21.5;
mast_slot_z1    = barrel_h + 22.0; // 64.0 mm
mast_slot_z2    = barrel_h + 48.0; // 90.0 mm

// 2-axis radial sensor head (cheek at Y = 3.6..6.0 mm, arm wraps to Y = 0)
head_cheek_t    = 2.4;
head_h          = 7.0;  // Local Z = -3.5 to +3.5
radial_travel   = 8.0;  // Horizontal slot stroke along X

// Preview coordinates for assembly view
cur_head_z      = mast_slot_z1 + preview_height * (mast_slot_z2 - mast_slot_z1);
cur_head_x      = mast_slot_x + (radial_travel / 2.0) - preview_radial_slide;

// ============================================================================
// UTILITY MODULES
// ============================================================================
module rounded_box_xy(x1, x2, y1, y2, z1, z2, r=1.5) {
    translate([0, 0, z1])
        hull() {
            for (x = [x1 + r, x2 - r], y = [y1 + r, y2 - r]) {
                translate([x, y, 0]) cylinder(r=r, h=z2 - z1);
            }
        }
}

module slot_xz(x1, z1, x2, z2, d, y_start, y_len) {
    hull() {
        translate([x1, y_start, z1]) rotate([-90, 0, 0]) cylinder(d=d, h=y_len);
        translate([x2, y_start, z2]) rotate([-90, 0, 0]) cylinder(d=d, h=y_len);
    }
}

// ============================================================================
// PART 1: BLEED BARREL BODY (Prints upright on Z=0, zero supports)
// ============================================================================
module barrel_body() {
    rear_face_x = -16.5;

    difference() {
        union() {
            // Main cylindrical clarinet barrel
            cylinder(d=barrel_od, h=barrel_h);

            // Front reed-side mounting rib (X-Z flat face at Y = +6.0 mm for bite_mast)
            rounded_box_xy(10.0, rib_x_max, 0.0, rib_y_face, 0.0, barrel_h, r=1.5);

            // Rear flat saddle (-X face) for elevated XGZP6847A pressure sensor
            rounded_box_xy(rear_face_x, -8.0, -8.5, 8.5, 0.0, barrel_h, r=1.5);

            // Lower C-clip arm on rear face to hold upward 3x5 mm pressure tap tube
            translate([rear_face_x - 3.6, 0, 2.0])
                cylinder(d=8.4, h=10.0);
        }

        // 1. Upper Yamaha Bb mouthpiece cork socket
        translate([0, 0, tube_socket_len + funnel_h - 0.05])
            cylinder(d=socket_id, h=socket_depth + 0.5);

        // 2. Smooth 45-deg top entry bevel so mouthpiece cork never catches or peels
        translate([0, 0, barrel_h - 1.2])
            cylinder(d1=socket_id, d2=socket_id + 2.4, h=1.3);

        // 3. Self-supporting 42.7-deg conical condensate funnel (no flat pooling ledge)
        translate([0, 0, tube_socket_len - 0.05])
            cylinder(d1=tube_socket_id, d2=socket_id, h=funnel_h + 0.1);

        // 4. Bottom female silicone tubing bore (grips 3x5 mm tubing airtight)
        translate([0, 0, -0.5])
            cylinder(d=tube_socket_id, h=tube_socket_len + 0.6);

        // Entry chamfer at Z=0 so 5 mm OD silicone tube feeds in easily
        translate([0, 0, -0.05])
            cylinder(d1=tube_socket_id + 0.9, d2=tube_socket_id, h=1.0);

        // 5. Two M2x3 mm brass heat-set insert holes on front rib (Y = +6.0 going -Y)
        for (bz = [mast_bolt_z1, mast_bolt_z2]) {
            translate([mast_bolt_x, rib_y_face - insert_depth, bz])
                rotate([-90, 0, 0])
                    cylinder(d=insert_hole_d, h=insert_depth + 0.5);
        }

        // 6. Two zip-tie / band slots behind XGZP6847A rear saddle (Z = 24 & 35 mm)
        for (tz = [24.0, 35.0]) {
            translate([rear_face_x + 1.8, -10.0, tz - 1.8])
                cube([2.2, 20.0, 3.6]);
        }

        // 7. Rear C-clip bore & snap opening for 5.0 mm OD silicone tap tube
        translate([rear_face_x - 3.6, 0, 1.5])
            cylinder(d=5.1, h=11.0);
        translate([rear_face_x - 8.5, -2.05, 1.5])
            cube([5.0, 4.1, 11.0]);

        // 8. Small alignment V-notch on top rim at +X (marks exact reed centerline)
        translate([barrel_od / 2.0, 0, barrel_h])
            rotate([0, 45, 0])
                cube([1.6, 1.6, 1.6], center=true);
    }

    // Internal dual annular compression rings inside bottom silicone socket
    for (rz = [3.5, 8.5]) {
        difference() {
            translate([0, 0, rz - 0.6])
                cylinder(d=tube_socket_id + 0.2, h=1.2);
            translate([0, 0, rz - 0.7])
                cylinder(d1=tube_socket_id, d2=tube_grip_id, h=0.7);
            translate([0, 0, rz])
                cylinder(d1=tube_grip_id, d2=tube_socket_id, h=0.7);
        }
    }
}

// ============================================================================
// PART 2: VERTICAL BITE MAST (Flat 2D plate in X-Z -> prints FLAT, 0 supports)
// ============================================================================
module bite_mast() {
    difference() {
        rounded_box_xy(mast_x_min, mast_x_max, rib_y_face, rib_y_face + mast_t, mast_z_bot, mast_z_top, r=1.8);

        // Two M2 mounting holes (bolt to barrel_body front rib via M2x6 mm screws)
        for (bz = [mast_bolt_z1, mast_bolt_z2]) {
            translate([mast_bolt_x, rib_y_face - 0.5, bz])
                rotate([-90, 0, 0])
                    cylinder(d=m2_clear_d, h=mast_t + 1.0);
        }

        // 26 mm continuous vertical M2 adjustment slot
        slot_xz(mast_slot_x, mast_slot_z1, mast_slot_x, mast_slot_z2,
                m2_clear_d, rib_y_face - 0.5, mast_t + 1.0);
    }
}

// ============================================================================
// PART 3: 2-AXIS RADIAL SS49E SENSOR HEAD (Prints upside-down on flat cap, 0 supports)
// Local origin (0, 0, 0) = center of 8 mm horizontal X-slot, Y=0 = reed centerline.
// ============================================================================
module bite_sensor_head() {
    cheek_y1 = rib_y_face - head_cheek_t; // 3.6 mm
    cheek_y2 = rib_y_face;                // 6.0 mm
    nose_x1  = -9.5;                      // Front protective bumper facing reed (-X)
    nose_x2  = -4.5;
    nose_w   = ss49e_w + 2.0;             // 6.4 mm total Y width centered on Y=0

    difference() {
        union() {
            // Slotted slider cheek riding flush against inner face of bite_mast
            rounded_box_xy(-6.0, 6.0, cheek_y1, cheek_y2, -head_h / 2.0, head_h / 2.0, r=1.4);

            // Cantilever bridge wrapping cleanly from cheek back to Y=0 reed centerline
            rounded_box_xy(-7.2, -3.4, -nose_w / 2.0, cheek_y2, -head_h / 2.0, head_h / 2.0, r=1.2);

            // Slim SS49E sensor nose centered squarely on Y=0 pointing -X toward reed
            rounded_box_xy(nose_x1, nose_x2, -nose_w / 2.0, nose_w / 2.0, -head_h / 2.0, head_h / 2.0, r=1.0);
        }

        // 1. Horizontal 8.0 mm radial M2 adjustment slot along X
        slot_xz(-radial_travel / 2.0, 0, radial_travel / 2.0, 0,
                m2_clear_d, cheek_y1 - 0.5, head_cheek_t + 1.0);

        // 2. Bottom-loading SS49E pocket (open at local Z = -3.5, solid cap at +Z!)
        //    Slide SS49E UP into pocket with marked sensitive flat face pointing -X (toward reed)
        translate([nose_x1 + ss49e_front_w, -ss49e_w / 2.0, -head_h / 2.0 - 0.2])
            cube([ss49e_t, ss49e_w, ss49e_h + 0.2]);

        // 3. Lead relief groove out bottom-rear of nose so 30AWG wires route cleanly toward mast
        translate([nose_x1 + ss49e_front_w + ss49e_t - 0.1, -1.6, -head_h / 2.0 - 0.2])
            cube([2.2, 3.2, 2.2]);
    }
}

// ============================================================================
// PART 4: ANTI-ROTATION SLIDE NUT (Holds 1x M2x3 mm brass insert behind head cheek)
// ============================================================================
module slide_nut() {
    nut_t = 4.2;
    difference() {
        union() {
            // Main rectangular backing block
            rounded_box_xy(-3.6, 3.6, 0, nut_t, -3.5, 3.5, r=1.0);

            // Anti-rotation tongue (rides inside bite_sensor_head's horizontal M2 slot)
            translate([-2.5, nut_t - 0.1, -1.05])
                cube([5.0, 1.4, 2.1]);
        }

        // M2x3 mm brass heat-set insert bore entering from tongue side
        translate([0, -0.2, 0])
            rotate([-90, 0, 0])
                cylinder(d=insert_hole_d, h=nut_t + 1.8);
    }
}

// ============================================================================
// PART 5: SWAPPABLE CALIBRATED BLEED ORIFICE PLUG (Prints upright, 0 supports)
// Push-fits into bottom 3x5 mm silicone drain tube exiting the 3 mm T-junction.
// ============================================================================
module bleed_plug(orifice_d = 2.2, notches = 2) {
    difference() {
        union() {
            // Knurled/notched grip flange (Z = 0..4.5 mm)
            cylinder(d=7.8, h=4.5);

            // Smooth tapered barb shank for 3.0 mm ID silicone tubing (Z = 4.5..12.5 mm)
            translate([0, 0, 4.5])
                cylinder(d=3.35, h=8.0);
            translate([0, 0, 8.2])
                cylinder(d1=3.85, d2=3.35, h=1.8);
            translate([0, 0, 7.2])
                cylinder(d1=3.35, d2=3.85, h=1.0);
        }

        // Calibrated central air-bleed & gravity condensation drain bore
        translate([0, 0, -0.5])
            cylinder(d=orifice_d, h=14.0);

        // Tactile identification notches around flange (1=1.8mm, 2=2.2mm, 3=2.6mm)
        for (n = [0 : notches - 1]) {
            rotate([0, 0, n * 60])
                translate([3.9, 0, 2.25])
                    rotate([0, 0, 45])
                        cube([1.3, 1.3, 5.0], center=true);
        }
    }
}

// ============================================================================
// RENDER DISPATCH
// ============================================================================
module full_assembly() {
    color("#2c2c2c") barrel_body();
    color("#454545") bite_mast();

    // Adjustable SS49E sensor head + anti-rotation slide nut
    translate([cur_head_x, 0, cur_head_z])
        color("#5e5e5e") bite_sensor_head();
    translate([mast_slot_x, rib_y_face - head_cheek_t - 4.2, cur_head_z])
        color("#757575") slide_nut();

    // Preview calibrated nominal bleed plug hanging below T-drain position
    translate([0, 0, -34])
        color("#1f6f8b") bleed_plug(bleed_nominal_d, 2);

    // Non-printable reference ghosts (mouthpiece, reed, 3x1 magnet, SS49E, T-drain, XGZP)
    %union() {
        // Yamaha 4C mouthpiece outline (tenon + tapered beak)
        translate([0, 0, barrel_h - 19.0]) cylinder(d=22.4, h=19.0);
        translate([0, 0, barrel_h])        cylinder(d1=24.4, d2=14.0, h=70.0);

        // 3x1 mm N52 bite magnet on reed vamp
        translate([cur_head_x - 11.2, 0, cur_head_z])
            rotate([0, 90, 0]) cylinder(d=3.0, h=1.0);

        // SS49E TO-92 sensor seated inside nose
        translate([cur_head_x - 9.5 + ss49e_front_w + 0.1, -2.05, cur_head_z - 1.5])
            cube([1.6, 4.1, 3.0]);

        // Vertical 3 mm barbed T-junction below barrel + side tap toward XGZP6847A
        translate([0, 0, -24]) cylinder(d=4.2, h=22);
        translate([-14, 0, -13]) rotate([0, 90, 0]) cylinder(d=4.2, h=14);

        // XGZP6847A 6-DIP sensor strapped onto rear saddle (port facing DOWN)
        translate([-23.5, -5.7, 21.0]) cube([6.8, 11.4, 17.4]);
        translate([-20.0, 0, 15.0])    cylinder(d=3.0, h=6.5);
    }
}

if (render_mode == "assembly") {
    if (cross_section) {
        difference() {
            full_assembly();
            translate([-35, -35, -45]) cube([80, 35, 165]);
        }
    } else {
        full_assembly();
    }
} else if (render_mode == "print_plate") {
    // 1. Barrel body upright on Z=0
    barrel_body();

    // 2. Bite mast laid flat on its back (Y -> Z)
    translate([36, -15, 0])
        rotate([90, 0, 0])
            translate([-mast_x_min, -rib_y_face - mast_t, -mast_z_bot])
                bite_mast();

    // 3. Sensor head flipped upside-down (solid top cap sits on Z=0 -> zero bridges)
    translate([38, 22, head_h / 2.0])
        rotate([180, 0, 0])
            bite_sensor_head();

    // 4. Anti-rotation slide nut laid flat (backing face on Z=0, tongue pointing UP)
    translate([56, 22, 0])
        rotate([-90, 0, 0])
            slide_nut();

    // 5. All 3 calibrated bleed plugs upright beside barrel (1.8, 2.2, 2.6 mm)
    translate([-28, -14, 0]) bleed_plug(bleed_tight_d,   1);
    translate([-28,   0, 0]) bleed_plug(bleed_nominal_d, 2);
    translate([-28,  14, 0]) bleed_plug(bleed_free_d,    3);
} else if (render_mode == "barrel") {
    barrel_body();
} else if (render_mode == "bite_mast") {
    rotate([90, 0, 0]) translate([-mast_x_min, -rib_y_face - mast_t, -mast_z_bot]) bite_mast();
} else if (render_mode == "sensor_head") {
    translate([0, 0, head_h / 2.0]) rotate([180, 0, 0]) bite_sensor_head();
} else if (render_mode == "slide_nut") {
    rotate([-90, 0, 0]) slide_nut();
} else if (render_mode == "bleed_plugs") {
    translate([-12, 0, 0]) bleed_plug(bleed_tight_d,   1);
    translate([  0, 0, 0]) bleed_plug(bleed_nominal_d, 2);
    translate([ 12, 0, 0]) bleed_plug(bleed_free_d,    3);
}