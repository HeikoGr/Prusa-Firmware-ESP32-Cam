// ============================================================
// Magnet corner holder for cam_case_v2 (Prusa CORE One)
// ============================================================
// Fully parametric rebuild: no mesh, no other file needed.
// Dimensions were measured from the original design.
//
// Based on Sam Lovick's parametric case (Printables 1907185), a remix of
// "ESP32 Camera Mod for CORE One" by KeepTheBOX (Printables 1193119).
// Changed by HeikoGr in 12/2026, see README.md. Licence: CC BY-NC-SA 4.0,
// as the originals (not the GPL of the firmware).
//
// Frame: the hexagon axis is Z. The case rim touches the flange at
// Z = 0, the plug points down (-Z), the magnet arms point up (+Z).
// Quick snap test before printing: cam_holder_fitring.scad
// This is also the print orientation: plug face down on the bed, no support.
// ============================================================

// Every number you may want to change is a real size in millimetres that you
// can check with calipers. Play = free space, per side unless noted.

/* [1 Magnets, mm] */
// Magnet: diameter
MAGNET_DIA  = 6.0;   // 0.1
// Magnet: thickness
MAGNET_THK  = 4.0;   // 0.1
// Magnet: play per side in its pocket
MAGNET_PLAY = 0.05;  // 0.01
// Magnet: how far it sits below the surface
MAGNET_SINK = 0.30;  // 0.05

/* [2 Case it fits, mm] */
// Case: inside width just below the lip, flat to flat (same value in cam_case_v2.scad)
RIM_IN_W    = 50.8;  // 0.1
// Case: inside width at the lip, flat to flat (same value in cam_case_v2.scad)
LIP_W       = 50.4;  // 0.1
// Case: lip height (same value in cam_case_v2.scad)
LIP_H       = 0.4;   // 0.1
// Case: inside width 2.5 mm below the lip edge, flat to flat
TIP_IN_W    = 49.37; // 0.01

/* [3 Latch, mm] */
// How far the latch bead hooks behind the lip, per side (more = holds stronger)
LATCH_HOOK  = 0.20;  // 0.01
// Length of the bead on each of the 6 sides, side length is about 29 (more = holds stronger)
LATCH_LEN   = 24.0;  // 1
// Play per side between plug and case
PLUG_PLAY   = 0.15;  // 0.01

/* [Hidden] */
RELIEF_DIA  = 3.0;     // push-out hole behind each magnet
MAGNET_TILT = 35.0;    // magnet axis, degrees from Z
MAGNET_R    = 20.2801; // centre of the magnet face: distance from the Z axis ...
MAGNET_Z    = 17.924;  // ... and height (both given by the printer's corner)
FLANGE_W    = 55.06;   // outside width, flat to flat, flush with the case rim
FLANGE_H    = 4.0;     // top of the flange above the joint
FLANGE_R    = 2.0;     // corner rounding
PLUG_H      = 2.5;     // plug depth
BEAD_LAND   = 0.2;     // full-height part of the bead (one layer)
GROOVE_H    = 0.5;     // bead starts this far below the flange
JOINT_PLAY  = 0.1;     // gap between the sloped flange underside and the case rim
JOINT_ANG   = 55;      // slope of the flange underside, degrees from horizontal
                       //   (prints without support; RIM_ANG in the case must match)
ARM_Z       = 2.0;     // height at which the wall distances below are measured
SIDE_LEAN   = 13.392;  // side walls of the arms lean in, degrees from vertical
INNER_X     = 6.0;     // inner wall of the arms: distance from the axis at height ARM_Z
INNER_LEAN  = atan(1/3);
ARM_R       = 2.0;     // fillet to the flange, and rounding of the top edges
SLOT_W      = 2.0;     // slot across the plug: width, steep gable roof (no support)
SLOT_Y      = -10.55;  // its centre line; ends line up with the case rim notches
SLOT_TOP    = 1.5;     // roof ridge height above the joint
SLOT_SIDE   = 0.0;     // height where the vertical sides end and the roof starts

// ---- calculated from the sizes above ----
FLANGE_APO  = FLANGE_W / 2;                                    // centre to face
CASE_SLOPE  = (RIM_IN_W - TIP_IN_W) / 2 / (PLUG_H - LIP_H);    // taper of the case wall

$fn = 96;
BIG = 100;             // "large enough" size for cutting bodies

// ============================================================
// helpers
// ============================================================
// hexagon by apothem (centre to face), a face at +X, rounded corners
module hexagon(a, r) {
    offset(r = r) rotate(30) circle(r = (a - r) / cos(30), $fn = 6);
}

// point (x,y,z) -> frame with the given axes (columns) at the origin
module frame(X, Y, Z) {
    multmatrix([[X[0], Y[0], Z[0], 0],
                [X[1], Y[1], Z[1], 0],
                [X[2], Y[2], Z[2], 0],
                [0, 0, 0, 1]]) children();
}

// ============================================================
// arms
// ============================================================
// One leaning wall, including the flange below it and the fillet between
// them. Drawn as a side view (x = outward, y = up), then extruded.
//   az: direction the wall faces,  t0: its distance at height ARM_Z
module wall(az, t0, lean) {
    rotate([0, 0, az]) rotate([90, 0, 0])
        linear_extrude(2 * BIG, center = true)
            offset(r = -ARM_R) offset(delta = ARM_R) {
                translate([-BIG, 0]) square([2 * BIG, FLANGE_H]);
                polygon([[-BIG, 0], [t0 + tan(lean) * ARM_Z, 0],
                         [t0 - tan(lean) * BIG, ARM_Z + BIG],
                         [-BIG, ARM_Z + BIG]]);
            }
}

// Magnet plane and one side wall, with the edge between them rounded.
// Drawn looking along that edge, then extruded along it. s = +1 / -1.
top_n = [sin(MAGNET_TILT), 0, cos(MAGNET_TILT)];         // magnet plane normal
top_d = MAGNET_R * top_n[0] + MAGNET_Z * top_n[2];       // ... and distance
module rounded_edge(s) {
    n = [cos(SIDE_LEAN) * cos(120), s * cos(SIDE_LEAN) * sin(120), sin(SIDE_LEAN)];
    d = ARM_Z * n[2];                                    // side wall plane
    c = cross(top_n, n);
    e = c / norm(c);                                     // edge direction
    u = cross(e, top_n);                                 // in the magnet plane
    nu = n * u;  nv = n * top_n;                         // side wall in 2D
    function on_side(v) = (d - nv * v) / nu;             // its u at height v
    frame(u, top_n, e) linear_extrude(2 * BIG, center = true)
        offset(r = ARM_R) offset(delta = -ARM_R)
            polygon([[on_side(top_d), top_d], [-BIG, top_d],
                     [-BIG, -BIG], [on_side(-BIG), -BIG]]);
}

// one arm on the +X side
module arm() {
    intersection() {
        linear_extrude(BIG) hexagon(FLANGE_APO, FLANGE_R);
        wall( 120, 0, SIDE_LEAN);
        wall(-120, 0, SIDE_LEAN);
        wall( 180, -INNER_X, INNER_LEAN);
        union() {                                        // top; leaves the
            intersection() { rounded_edge(1); rounded_edge(-1); }  // fillets
            translate([-BIG, -BIG, -1]) cube([2 * BIG, 2 * BIG, 7]); // alone
        }
    }
}

// magnet pocket and push-out hole of the arm on the +X side
module magnet_cut() {
    translate([MAGNET_R, 0, MAGNET_Z]) rotate([0, MAGNET_TILT, 0]) {
        translate([0, 0, -(MAGNET_THK + MAGNET_SINK)])
            cylinder(h = MAGNET_THK + MAGNET_SINK + 10, d = MAGNET_DIA + 2 * MAGNET_PLAY);
        translate([0, 0, -40]) cylinder(h = 40, d = RELIEF_DIA);
    }
}

// ============================================================
// plug
// ============================================================
// half-width available at depth d below the rim
function wall_apo(d) = RIM_IN_W / 2 - CASE_SLOPE * max(0, d - LIP_H) - PLUG_PLAY;
groove_apo = LIP_W / 2 - PLUG_PLAY;
bead_apo   = LIP_W / 2 + LATCH_HOOK;
bead_end   = GROOVE_H + BEAD_LAND + 0.8;   // bead has run out into the taper here
// apothem of the plug body at depth d: straight taper from groove to tip
body_top   = min(groove_apo, wall_apo(GROOVE_H));
function body_apo(d) = body_top + (wall_apo(PLUG_H) - body_top) * (d - GROOVE_H) / (PLUG_H - GROOVE_H);

// hexagonal loft from depth d0 (apothem a0) to depth d1 (apothem a1)
module loft(d0, a0, d1, a1) {
    hull() {
        translate([0, 0, -d0 - 0.001]) linear_extrude(0.001) hexagon(a0, 1.5);
        translate([0, 0, -d1])         linear_extrude(0.001) hexagon(a1, 1.5);
    }
}

module snap_plug() {
    // 1. groove for the case lip (runs up into the flange)
    translate([0, 0, -GROOVE_H - 0.01])
        linear_extrude(GROOVE_H + JOINT_PLAY + 0.02) hexagon(groove_apo, 1.5);
    // 2. tapered body, parallel to the case wall
    loft(GROOVE_H, body_top, PLUG_H, wall_apo(PLUG_H));
    // 3. snap bead: flat on top (holds the lip), sloped below (lead-in)
    intersection() {
        union() {
            loft(GROOVE_H, bead_apo, GROOVE_H + BEAD_LAND, bead_apo);
            loft(GROOVE_H + BEAD_LAND, bead_apo, bead_end, body_apo(bead_end));
        }
        for (i = [0 : 2]) rotate(60 * i) cube([80, LATCH_LEN, 6], center = true);
    }
}

// Everything above the sloped joint: the flange underside rises outward from
// the groove, so each layer is carried by the one below.
joint_z = JOINT_PLAY + (FLANGE_APO - LIP_W / 2) * tan(JOINT_ANG);   // at the outer edge
module above_joint() {
    hull() {
        translate([0, 0, JOINT_PLAY - PLUG_PLAY * tan(JOINT_ANG)])
            linear_extrude(0.001) hexagon(groove_apo, 1.5);
        translate([0, 0, joint_z]) linear_extrude(BIG) hexagon(FLANGE_APO, FLANGE_R);
    }
}

module slot_cut() {
    translate([0, SLOT_Y, 0]) rotate([90, 0, 90])
        linear_extrude(2 * BIG, center = true)
            polygon([[-SLOT_W / 2, -BIG], [SLOT_W / 2, -BIG], [SLOT_W / 2, SLOT_SIDE],
                     [0, SLOT_TOP], [-SLOT_W / 2, SLOT_SIDE]]);
}

// ============================================================
// result
// ============================================================
module cam_holder() {
    difference() {
        union() {
            intersection() {                             // flange and arms
                union() {
                    translate([0, 0, -1]) linear_extrude(FLANGE_H + 1) hexagon(FLANGE_APO, FLANGE_R);
                    for (i = [0 : 2]) rotate(120 * i) arm();
                }
                above_joint();
            }
            snap_plug();
        }
        for (i = [0 : 2]) rotate(120 * i) magnet_cut();
        slot_cut();
    }
}

cam_holder();
