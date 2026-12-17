include <params.scad>
use <parts/barrel.scad>
use <parts/body_clamshell.scad>
use <parts/key_plates.scad>
use <modules/rocker_key.scad>

// Set PART via OpenSCAD Customizer or CLI (-D 'PART="upper_front"')
PART = "assembly"; // [assembly, exploded, barrel, bleed_plugs, upper_front, upper_rear, lower_front, lower_rear, end_cap, plate_trills, plate_lh_pinky, plate_rh_pinky, all_levers]

// Seat carrier plates flush onto the +2.2 mm saddle (seat floor at r_offset = +0.6 mm)
module mount_plate_on_body(plate_anchor) {
    place_on_body(plate_anchor[0], plate_anchor[1], r_offset = 0.6)
        rotate([-90, 0, 0])
            rotate([0, 0, 90])
                children();
}

module render_full_assembly(explode = 0) {
    // Section A: Barrel
    color("DimGray")
        translate([0, 0, explode * 22])
            mouthpiece_barrel();

    // Section B: Slim 28 mm Upper Joint Clamshell
    color("SlateGray") upper_front_shell();
    color("DarkSlateGray")
        translate([0, -explode * 18, 0])
            upper_rear_shell();

    // Section C: Slim-to-Pod Lower Joint Clamshell
    color("SlateGray")
        translate([0, 0, -explode * 16])
            lower_front_shell();
    color("DarkSlateGray")
        translate([0, -explode * 18, -explode * 16])
            lower_rear_shell();

    // Section D: Bell End Cap
    color("DimGray")
        translate([0, 0, -explode * 36])
            end_cap();

    // Compact Staggered 2x2 Carrier Plates + Levers
    color("SteelBlue")
        mount_plate_on_body(PLATE_TRILLS)
            translate([0, 0, explode * 16])
                rh_trill_plate(include_levers = true);

    color("SteelBlue")
        mount_plate_on_body(PLATE_LH_PINKY)
            translate([0, 0, explode * 16])
                lh_pinky_plate(include_levers = true);

    color("SteelBlue")
        translate([0, 0, -explode * 16])
            mount_plate_on_body(PLATE_RH_PINKY)
                translate([0, 0, explode * 16])
                    rh_pinky_plate(include_levers = true);

    // 5 Single-Mount Hall Levers
    for (k = SINGLE_HALL_KEYS) {
        z_shift = (k[1] > Z_UPPER_END) ? -explode * 16 : 0;
        y_shift = (k[2] == 6.0) ? -explode * 18 : 0;
        color("LightSteelBlue")
            translate([0, y_shift, z_shift])
                place_on_body(k[1], k[2], r_offset = -0.6)
                    rotate([-90, 0, 0])
                        rotate([0, 0, 90])
                            rocker_lever(k[3], k[4], k[4] + 2.5, 0.0, k[6], k[5], 0.0, k[7]);
    }

    // Internal PCB Ghost Visualization (semi-transparent)
    %translate([-ESP32_W / 2, -6.5, z_world(ESP32_Z_CENTER) - ESP32_L / 2 - explode * 16])
        cube([ESP32_W, 8.0, ESP32_L]);
    %translate([-MUX_W / 2, -5.5, z_world(MUX_A_Z_CENTER) - MUX_L / 2])
        cube([MUX_W, 4.5, MUX_L]);
    %translate([-MUX_W / 2, -5.5, z_world(MUX_B_Z_CENTER) - MUX_L / 2 - explode * 16])
        cube([MUX_W, 4.5, MUX_L]);
}

// --- Part Router ---
if (PART == "assembly")            render_full_assembly(explode = 0);
else if (PART == "exploded")       render_full_assembly(explode = 1);
else if (PART == "barrel")         mouthpiece_barrel();
else if (PART == "bleed_plugs") {
    for (i = [0 : 2]) translate([i * 14, 0, 0]) bleed_plug([1.5, 2.0, 2.5][i]);
}
else if (PART == "upper_front")    upper_front_shell();
else if (PART == "upper_rear")     upper_rear_shell();
else if (PART == "lower_front")    lower_front_shell();
else if (PART == "lower_rear")     lower_rear_shell();
else if (PART == "end_cap")        end_cap();
else if (PART == "plate_trills")   rh_trill_plate(include_levers = false);
else if (PART == "plate_lh_pinky") lh_pinky_plate(include_levers = false);
else if (PART == "plate_rh_pinky") rh_pinky_plate(include_levers = false);
else if (PART == "all_levers")     all_rocker_levers_print_plate();
