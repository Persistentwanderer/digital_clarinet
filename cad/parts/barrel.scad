include <../params.scad>
use <../modules/sensors.scad>

// Section A: Mouthpiece Test Barrel (Z = 0..65 mm)
// Thickened 31.5 mm collar around cork & bite sensor, tapering smoothly to 28.0 mm grip OD.
module mouthpiece_barrel() {
    len = Z_BARREL_END;
    tenon_od = BODY_OD - 2 * TENON_WALL - TENON_CLEARANCE;

    translate([0, 0, z_world(len)])
    difference() {
        union() {
            // Lower tapered body (Z = 36..65 -> local z = 0..29)
            cylinder(h = 29.0, d1 = BODY_OD, d2 = BARREL_TOP_OD);
            // Upper reinforced collar (Z = 0..36 -> local z = 29..65)
            translate([0, 0, 29.0 - EPS])
                cylinder(h = len - 29.0 + EPS, d = BARREL_TOP_OD);
            // Lower tenon spigot mating into Upper Joint (Z = 65..77 mm)
            translate([0, 0, -TENON_LEN])
                cylinder(h = TENON_LEN + EPS, d = tenon_od);
        }

        // Upper Yamaha mouthpiece cork socket (Z = 0..26 mm)
        translate([0, 0, len - BARREL_SOCKET_H])
            cylinder(h = BARREL_SOCKET_H + EPS, d = YAMAHA_CORK_ID);

        // Central breath plenum funneling to barbed 3 mm T-junction & drain bleed plug
        translate([0, 0, -TENON_LEN - EPS])
            cylinder(h = len + TENON_LEN - BARREL_SOCKET_H + 1.0, d = 13.0);

        // Swappable drain bleed plug socket at 12:00 front-bottom of barrel
        translate([0, BODY_R - 6.0, 14.0])
            rotate([-90, 0, 0])
                cylinder(h = 10.0, d = BLEED_PLUG_OD + 0.2);

        // Side pressure tap routing channel for 3x5 mm silicone tube to XGZP6847A
        translate([5.5, -4.0, -TENON_LEN - EPS])
            cylinder(h = 34.0, d = TUBE_PORT_D);

        // CH_BITE SS49E Hall sensor pocket on rear 6:00 reed side (Z = 16 mm)
        // Outer surface at Y = -BARREL_TOP_OD/2 = -15.75; cork ID at Y = -11.30 (4.45 mm wall)
        translate([0, -(BARREL_TOP_OD / 2), len - 16.0])
            rotate([90, 0, 0])
                ss49e_pocket_cutout(cover_skin = 0.6);

        // Bite sensor wire routing groove down into Upper Joint
        translate([-2.0, -13.2, -TENON_LEN - EPS])
            cube([4.0, 2.8, len + TENON_LEN - 16.0]);
    }
}

// Swappable bleed plug generator (1.5, 2.0, and 2.5 mm bores)
module bleed_plug(bore_d = 2.0) {
    difference() {
        union() {
            cylinder(h = 7.5, d = BLEED_PLUG_OD);
            cylinder(h = 2.0, d = BLEED_PLUG_OD + 2.8);
        }
        translate([0, 0, -EPS])
            cylinder(h = 7.5 + 2 * EPS, d = bore_d);
    }
}

// Standalone preview
mouthpiece_barrel();
for (i = [0 : 2]) {
    translate([28 + i * 14, 0, z_world(Z_BARREL_END)])
        bleed_plug([1.5, 2.0, 2.5][i]);
}
