// ============================================================
// Fit ring for cam_holder.scad
// ============================================================
// Plug and flange only, hollow: a quick print to check
// the snap fit in cam_case_v2 before printing the whole holder.
// Stands alone. When the fit is right, copy the values of
// sections 1 and 2 to cam_holder.scad (same names).
//
// Based on Sam Lovick's parametric case (Printables 1907185), a remix of
// "ESP32 Camera Mod for CORE One" by KeepTheBOX (Printables 1193119).
// Changed by HeikoGr in 12/2026, see README.md. Licence: CC BY-NC-SA 4.0,
// as the originals (not the GPL of the firmware).
//
// Print: plug face down on the bed (as modelled), 0.2 mm layers, no support.
// ============================================================

// Every number you may want to change is a real size in millimetres that you
// can check with calipers. Play = free space, per side unless noted.

/* [1 Case it fits, mm] */
// Case: inside width just below the lip, flat to flat (same value in cam_case_v2.scad)
RIM_IN_W    = 50.8;  // 0.1
// Case: inside width at the lip, flat to flat (same value in cam_case_v2.scad)
LIP_W       = 50.4;  // 0.1
// Case: lip height (same value in cam_case_v2.scad)
LIP_H       = 0.4;   // 0.1
// Case: inside width 2.5 mm below the lip edge, flat to flat
TIP_IN_W    = 49.37; // 0.01

/* [2 Latch, mm] */
// How far the latch bead hooks behind the lip, per side (more = holds stronger)
LATCH_HOOK  = 0.20;  // 0.01
// Length of the bead on each of the 6 sides, side length is about 29 (more = holds stronger)
LATCH_LEN   = 24.0;  // 1
// Play per side between plug and case
PLUG_PLAY   = 0.15;  // 0.01

/* [Hidden] */
FLANGE_W    = 55.06;   // outside width, flat to flat, flush with the case rim
FLANGE_H    = 4.0;     // top of the flange above the joint
FLANGE_R    = 2.0;     // corner rounding
PLUG_H      = 2.5;     // plug depth
BEAD_LAND   = 0.2;     // full-height part of the bead (one layer)
GROOVE_H    = 0.5;     // bead starts this far below the flange
JOINT_PLAY  = 0.1;     // gap between the sloped flange underside and the case rim
JOINT_ANG   = 55;      // slope of the flange underside, degrees from horizontal
                       //   (prints without support; RIM_ANG in the case must match)
RING_IN_W   = 40.0;    // inside width of the ring, flat to flat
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
module fit_ring() {
    difference() {
        union() {
            intersection() {
                translate([0, 0, -1]) linear_extrude(FLANGE_H + 1) hexagon(FLANGE_APO, FLANGE_R);
                above_joint();
            }
            snap_plug();
        }
        translate([0, 0, -10]) linear_extrude(20) hexagon(RING_IN_W / 2, 1.5);
        slot_cut();
    }
}

fit_ring();
