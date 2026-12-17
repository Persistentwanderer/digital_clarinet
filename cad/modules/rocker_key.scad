include <../params.scad>
use <sensors.scad>

// Compact stationary rocker cradle.
// Local frame: Z = 0 is plate top; +X is spring/paddle side, -X is magnet/SS49E side.
// Total clevis Y width = 7.4 mm (4.4 mm hub slot + 2 x 1.5 mm ears).
module rocker_cradle(tail_len = 6.5, clevis_w = 4.6, dir = 1) {
    scale([dir, 1, 1]) {
        for (sy = [-1, 1]) {
            translate([0, sy * (clevis_w / 2 + 0.8), 0])
                difference() {
                    hull() {
                        translate([-2.2, -0.75, 0]) cube([4.4, 1.5, 1.0]);
                        translate([0, 0, 4.8])
                            rotate([90, 0, 0])
                                cylinder(h = 1.5, d = 4.8, center = true);
                    }
                    translate([0, 0, 4.8])
                        rotate([90, 0, 0])
                            cylinder(h = 3.5, d = DOWEL_REAM_D, center = true);
                }
        }
        // Up-stop ledge under magnet tail (apply 0.5-1.0 mm 3M silicone damper pad here)
        translate([-tail_len + 0.5, -1.8, 0])
            cube([2.4, 3.6, 2.0]);
    }
}

// Subtracted spring & SS49E pockets directly under rocker_cradle()
module rocker_plate_cutouts(tail_len = 6.5, spring_len = 5.5, dir = 1) {
    scale([dir, 1, 1]) {
        // Blind pocket for 3 mm OD micro compression spring under +X arm
        translate([spring_len, 0, -SPRING_POCKET_H])
            cylinder(h = SPRING_POCKET_H + EPS, d = SPRING_POCKET_D);

        // SS49E Hall sensor pocket centered under -X magnet tail
        translate([-tail_len, 0, 0])
            ss49e_pocket_cutout(cover_skin = 0.45);
    }
}

// Moving shortened rocker lever with optional cranked / tiered ergonomic paddle.
// paddle_x (> 0) and paddle_y are specified in the lever's pre-dir local frame
// (so paddle_x is ALWAYS on the spring side of the pivot for proper fulcrum physics).
module rocker_lever(
    tail_len    = 6.5,
    spring_len  = 5.5,
    paddle_x    = 7.5,
    paddle_y    = 0.0,
    paddle_l    = 9.0,
    paddle_w    = 7.5,
    tier_z      = 0.0,
    dir         = 1,
    tilt_deg    = 0
) {
    scale([dir, 1, 1])
    translate([0, 0, 4.8])
    rotate([0, tilt_deg, 0])
    translate([0, 0, -4.8])
    difference() {
        union() {
            // Central pivot hub (4.2 mm wide inside 4.6 mm clevis -> smooth 0.2 mm/side play)
            translate([0, 0, 4.8])
                rotate([90, 0, 0])
                    cylinder(h = 4.2, d = 4.8, center = true);

            // Magnet actuation tail (-X side)
            hull() {
                translate([0, 0, 4.8])
                    rotate([90, 0, 0])
                        cylinder(h = 3.8, d = 3.8, center = true);
                translate([-tail_len, 0, 3.3])
                    cylinder(h = 2.6, d = 4.4);
            }

            // Spring arm (+X side)
            hull() {
                translate([0, 0, 4.8])
                    rotate([90, 0, 0])
                        cylinder(h = 3.8, d = 3.8, center = true);
                translate([spring_len, 0, 5.6])
                    cylinder(h = 2.4, d = 4.8);
            }

            // Cranked neck from spring post to ergonomic tiered paddle center
            hull() {
                translate([spring_len, 0, 6.2])
                    cylinder(h = 1.8, d = 3.8);
                translate([paddle_x, paddle_y, 7.2 + tier_z])
                    cylinder(h = 1.8, d = 3.8);
            }

            // Sculpted rounded finger spatula cap
            translate([paddle_x, paddle_y, 8.2 + tier_z])
                scale([paddle_l / paddle_w, 1, 0.36])
                    sphere(d = paddle_w);
        }

        // 2.0 mm H7 reamable pivot axle bore
        translate([0, 0, 4.8])
            rotate([90, 0, 0])
                cylinder(h = 7.0, d = DOWEL_REAM_D, center = true);

        // 2x1 mm N52 disc magnet press-fit pocket on underside of tail
        translate([-tail_len, 0, 3.3 - EPS])
            cylinder(h = MAGNET_KEY_H + EPS, d = MAGNET_KEY_D);

        // Shallow centering dimple on underside of spring arm for 3 mm spring top
        translate([spring_len, 0, 5.6 - EPS])
            cylinder(h = 1.0, d = SPRING_POCKET_D);
    }
}
