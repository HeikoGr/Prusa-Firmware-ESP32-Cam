// ============================================================
// Test rig for cam_case_v2.scad
// ============================================================
// Floor, camera seat, side pegs and back stopper only: a quick print to
// check that the boards click in before printing the whole case.
// Stands alone. Sections 1 and 2 are the same as in cam_case_v2.scad: when
// the rig fits, copy your values there (same names).
//
// Based on Sam Lovick's parametric case (Printables 1907185), a remix of
// "ESP32 Camera Mod for CORE One" by KeepTheBOX (Printables 1193119).
// Changed by HeikoGr in 12/2026, see README.md. Licence: CC BY-NC-SA 4.0,
// as the originals (not the GPL of the firmware).
//
// Print: plate down on the bed.
// ============================================================

// Every number you may want to change is a real size in millimetres that you
// can check with calipers. Play = free space, per side unless noted.

/* [1 Measured parts, mm] */
// Camera housing: width
CAMERA_W    = 8.6;   // 0.1
// Camera plus its glued heatsink: total height
CAMERA_H    = 12.0;  // 0.1
// Lower board (SD card, camera cable): width
LOWER_W     = 18.0;  // 0.1
// Lower board: thickness of the bare board
LOWER_T     = 1.2;   // 0.05
// Gap between the boards: top of the lower one to underside of the XIAO
PCB_GAP     = 2.5;   // 0.1
// XIAO: width
XIAO_W      = 17.8;  // 0.1
// XIAO: length
XIAO_L      = 21.0;  // 0.1
// XIAO: thickness of the bare board
XIAO_THK    = 1.25;  // 0.05
// Heatsink on the XIAO: width across the board
HEATSINK_W  = 10.4;  // 0.1
// Heatsink: sideways offset from the board centre, + = away from the Wi-Fi cable
HEATSINK_X  = 0.0;   // 0.1
// Heatsink: height above the board (preview only)
HEATSINK_H  = 9.0;   // 0.1
// Heatsink: length (preview only)
HEATSINK_L  = 18.0;  // 0.1

/* [2 Fit, mm] */
// Camera: squeeze per side at the small beads (0 = just touching)
CAMERA_GRIP = 0.10;  // 0.01
// Camera: play per side in the rest of the seat
CAMERA_PLAY = 0.05;  // 0.01
// Air between the camera heatsink and the lower board
UNDER_AIR   = 3.0;   // 0.1
// Boards: play per side between board edge and peg
SIDE_PLAY   = 0.3;   // 0.05
// XIAO: play above and below it in its slot
XIAO_PLAY   = 0.20;  // 0.05
// Lower board: play above it in its slot
LOWER_PLAY  = 0.45;  // 0.05
// Snap bumps: length, measured from the peg face
BUMP_LEN    = 0.9;   // 0.05
// Heatsink: free space per side in the back wall
HEATSINK_PLAY = 0.7; // 0.1

/* [Hidden] */
// ---- same values as in cam_case_v2.scad ----
WALL       = 2.0;     // floor thickness
LENS_DIA   = 8.0;     // lens hole
BASE_W     = 31.196;  // hexagon at the lens end, flat to flat
HEX_ROT    = -45.26;  // direction of face 0, degrees
CAM_FACE   = 1;       // front face: the camera seat and boards are square to it
CAM_OFFSET = [2.07,-7.72];  // lens position from the case axis (as the original)
CAM_RIM_H  = 3.0;     // seat wall height above the inner floor
CAM_RIM_W  = 1.2;     // seat wall thickness
CAM_CORNER = 1.0;     // each seat wall stops this far short of the corner
BACK_Y     = 20.3;    // lens centre to the back edge of both boards
LEAD_IN    = 1.2;     // height of the sloped lead-in on the top bump
PEG_T      = 2.0;     // peg thickness (the direction it flexes)
PEG_L      = 13.0;    // peg length front to back (stops short of the Wi-Fi cable)
PEG_Y0     = 3.5;     // lens centre to the front end of each peg
STOP_T     = 2.0;     // back stopper thickness
LOWER_L    = 11.0;    // lower board length (preview only)
SD_PROTRUDE = 10.0;   // SD card sticks out of the lower board (preview only)
// The board-to-board connector sits 0.7 mm from the back edge of the lower
// board, so a bump there would hit it. The side pegs hold that board.
STOP_BUMP1 = false;   // true = also put the lower bump on the back stopper

// ---- internal names, calculated from the sizes above ----
CAM_IN     = CAMERA_W + 2*CAMERA_PLAY;             // inside of the camera seat
CAM_GRIP   = CAMERA_PLAY + CAMERA_GRIP;            // bead height on each seat wall
SEAT_Z     = WALL + CAMERA_H + UNDER_AIR;          // underside of the lower board
XIAO_BOT   = SEAT_Z + LOWER_T + PCB_GAP;           // underside of the XIAO
XIAO_TOP   = XIAO_BOT + XIAO_THK;                  // top of the XIAO
STOP_Y0    = BACK_Y;                               // inner face of the back stopper
// regular base hexagon; face k runs HEX[k] -> HEX[k+1]
BASE_APO = BASE_W/2;
HEX = [for(k=[0:5]) let(a=HEX_ROT-90+60*k-30, R=BASE_APO/cos(30)) [R*cos(a), R*sin(a)]];

$fn = 48;

// ============================================================
// helpers
// ============================================================
function fth(i)=atan2(HEX[(i+1)%6][1]-HEX[i][1], HEX[(i+1)%6][0]-HEX[i][0]);   // face direction
// interior frame: centred on the lens, square to the front face
//   local +x = along the front face, local -y = toward the front face
module in_frame(){ translate(CAM_OFFSET) rotate([0,0,fth(CAM_FACE)]) children(); }

// ============================================================
// parts
// ============================================================
// four separate walls the camera pushes between; open corners. A small bead near
// the top of each wall, sloped above and below, grips the camera.
module camera_seat(){
  w = CAM_IN - 2*CAM_CORNER;
  zt = WALL + CAM_RIM_H;
  in_frame() for(a=[0,90,180,270]) rotate([0,0,a]) translate([-w/2, CAM_IN/2, 0]) {
    cube([w, CAM_RIM_W, zt]);
    if (CAM_GRIP > 0) rotate([90,0,90]) linear_extrude(w)       // bead, pointing inward
      polygon([[0.01, zt], [-CAM_GRIP, zt-0.5], [-CAM_GRIP, zt-0.9], [0.01, zt-1.3]]);
  }
}
module lens_hole(){ in_frame() translate([0,0,-1]) cylinder(h=WALL+2, d=LENS_DIA); }

// Snap profile shared by the pegs and the stopper, in (inward, z):
//   ledge  - the lower board rests on its flat top at SEAT_Z
//   bump 1 - fills the gap between the boards: its flat underside sits just over
//            the lower board, its steep top meets the upper board's underside
//   bump 2 - flat underside just over the upper board, sloped lead-in on top
// Pressing the stack down rides each board over the slopes; the pegs flex out
// and spring back with each board edge trapped in its own slot.
// xe = how far in from this face the upper board's edge sits.
function zb1() = SEAT_Z + LOWER_T + LOWER_PLAY;
function zb2() = XIAO_TOP + XIAO_PLAY;
function zx()  = XIAO_BOT - XIAO_PLAY;             // top of bump 1
module snap_profile(xe, bump1=true){
  polygon([[-0.01, SEAT_Z-1.5], [-0.01, SEAT_Z], [1.5, SEAT_Z]]);                                     // ledge
  if (bump1) polygon([[-0.01, zb1()], [BUMP_LEN, zb1()], [xe, zx()-0.05], [-0.01, zx()-0.05+(xe>0.3?0.35:0)]]);  // bump 1
  polygon([[-0.01, zb2()], [BUMP_LEN, zb2()], [-0.01, zb2()+LEAD_IN]]);                                   // bump 2
}
// extrude a profile along Y over [0,len]; profile x -> +X (inward), z -> Z
module along_y(len){ translate([0,len,0]) rotate([90,0,0]) linear_extrude(len) children(); }
function peg_top() = zb2() + LEAD_IN + 0.6;

// side peg on the -x side, bumps pointing +x (mirrored for the other side)
module side_peg(){
  x0 = -(LOWER_W/2 + SIDE_PLAY);
  translate([x0-PEG_T, PEG_Y0, 0]) cube([PEG_T, PEG_L, peg_top()]);
  translate([x0, PEG_Y0, 0]) along_y(PEG_L) snap_profile(SIDE_PLAY + (LOWER_W-XIAO_W)/2);
}
// wall behind the stack; stops the longer upper board. A window in the middle
// clears the heatsink, so the upper board is held at its two back corners.
module stopper(){
  w = LOWER_W + 2;
  difference(){
    union(){
      translate([-w/2, STOP_Y0, 0]) cube([w, STOP_T, peg_top()]);
      translate([-w/2, STOP_Y0, 0]) rotate([0,0,-90]) along_y(w) snap_profile(0, STOP_BUMP1);
    }
    heatsink_window();
  }
}
module heatsink_window(){
  ww = HEATSINK_W + 2*HEATSINK_PLAY;
  translate([HEATSINK_X-ww/2, STOP_Y0-BUMP_LEN-1, XIAO_TOP-XIAO_PLAY]) cube([ww, STOP_T+BUMP_LEN+2, 20]);
}
module retention(){ in_frame(){ stopper(); side_peg(); mirror([1,0,0]) side_peg(); } }

// test rig: a plate under the camera seat, pegs and stopper; no walls
module base_plate(){
  y0 = -(CAM_IN/2 + CAM_RIM_W) - 2.5;
  y1 = STOP_Y0 + STOP_T + 1.5;
  xw = LOWER_W + 2*(SIDE_PLAY+PEG_T) + 3;
  in_frame() translate([-xw/2, y0, 0]) linear_extrude(WALL)
    offset(r=1.5) offset(delta=-1.5) square([xw, y1-y0]);
}
module test_rig(){
  difference(){ union(){ base_plate(); camera_seat(); retention(); } lens_hole(); }
}

// electronics, shown in preview only (%)
module mock(){
  in_frame(){
    %translate([0,0,WALL]) linear_extrude(CAMERA_H) square(CAMERA_W,center=true);
    %translate([-LOWER_W/2, BACK_Y-LOWER_L, SEAT_Z]) cube([LOWER_W,LOWER_L,LOWER_T]);
    %translate([-5.5, BACK_Y-LOWER_L-SD_PROTRUDE, SEAT_Z-1.1]) cube([11,SD_PROTRUDE,1.0]);
    %translate([-XIAO_W/2, BACK_Y-XIAO_L, XIAO_BOT]) cube([XIAO_W,XIAO_L,XIAO_THK]);
    %translate([HEATSINK_X-HEATSINK_W/2, BACK_Y-0.2-HEATSINK_L, XIAO_TOP]) cube([HEATSINK_W,HEATSINK_L,HEATSINK_H]);
  }
}

test_rig();
mock();
