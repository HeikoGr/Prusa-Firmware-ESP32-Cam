// ============================================================
// ESP32 camera case v2 for the Prusa CORE One  (parametric, PETG)
//
// Holds a Seeed XIAO ESP32-S3 (upper board) on the XIAO ESP32S3 expansion
// board with the microSD slot and camera FPC (lower board), with an OV5640
// camera in a seat behind the lens hole. Clips onto cam_holder.scad, the
// three-magnet corner holder. Outer size, lens position and rim-notch positions
// follow the original design.
//
// Based on Sam Lovick's parametric case (Printables 1907185), a remix of
// "ESP32 Camera Mod for CORE One" by KeepTheBOX (Printables 1193119).
// Changed by HeikoGr in 12/2026, see README.md. Licence: CC BY-NC-SA 4.0,
// as the originals (not the GPL of the firmware).
//
// Frame: the frustum axis is Z. The lens face is at Z = 0 (the camera looks
// down -Z); the open end, which clips onto the holder, is at Z = H + RIM_H.
//
// Print: lens face down on the bed, PETG, supports on (auto). The original was
// tested on a CORE One, 0.6 mm nozzle, 0.20mm STRUCTURAL, 2 perimeters, 240/85 C.
//
// Assembly: camera into its seat; then press the two-board stack (lower board
// first, XIAO above it) straight down from the open end until each board
// clicks into its own slot in the side pegs and the back stopper.
// Quick fit check of the boards: cam_case_v2_testrig.scad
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

/* [3 Case, mm] */
// Height, lens face to the lip (the sloped rim comes on top)
H           = 35.0;  // 0.5
// Wall thickness, also the floor
WALL        = 2.0;   // 0.1
// Outside width of the hexagon at the lens end, flat to flat
BASE_W      = 31.196;
// Lens hole: diameter
LENS_DIA    = 8.0;   // 0.1
// Inside width just below the lip, flat to flat (same value in cam_holder.scad)
RIM_IN_W    = 50.8;  // 0.1
// Inside width at the lip, flat to flat (same value in cam_holder.scad)
LIP_W       = 50.4;  // 0.1
// Lip: height (same value in cam_holder.scad)
LIP_H       = 0.4;   // 0.1
// USB/SD opening: width
OPENING_W   = 17.0;  // 0.5
// USB/SD opening: height
OPENING_H   = 20.0;  // 0.5
// USB/SD opening: its centre above the lens face
OPENING_Z   = 18.9;  // 0.1

/* [Hidden] */
EDGE_R     = 1.5;     // outer corner rounding
HEX_ROT    = -45.26;  // direction of face 0, degrees
RIM_ANG    = 55;      // slope of the rim, degrees from horizontal (JOINT_ANG in the holder)
RIM_TIP    = 0.5;     // width of the flat top edge of the rim
FRONT_FACE = 1;       // the one USB-C + SD opening
OPENING_R  = 2.0;     // its corner radius
VENT_FACES = [0,2,3,4,5]; // cooling grilles on every other face
VENT_SLOT  = 1.6;     // slot width
VENT_BAR   = 1.7;     // bar between slots
VENT_ANG   = 16;      // slot lean either side of the face's centre line, degrees
VENT_GAP   = 2.0;     // solid spine down the middle of each face
VENT_EDGE  = 3.0;     // solid margin at each face corner
VENT_Z0    = WALL + 3; // grille starts this far above the lens face
VENT_Z1    = H - 4;   // ... and stops this far below the lip
NOTCHES    = [[4, 26.90], [1, 3.15]];  // [face, mm along the rim from corner HEX[face]]
NOTCH_W    = 2.5;     // width along the face
NOTCH_DEPTH = 1.5;    // depth down from the lip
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
// taper chosen so the inside is RIM_IN_W wide at z = H-LIP_H
TOP_SCALE = 1 + ((RIM_IN_W/2 + WALL)/BASE_APO - 1) * H/(H-LIP_H);
RIM_APO = BASE_APO*TOP_SCALE;                             // outer half-width at the rim
RIM_H   = (RIM_APO - RIM_TIP - LIP_W/2)*tan(RIM_ANG);     // height of the slope above H

$fn = 48;

// ============================================================
// helpers
// ============================================================
function scl(p,s)=[for(q=p)[q[0]*s,q[1]*s]];
function fmid(i)=[(HEX[i][0]+HEX[(i+1)%6][0])/2,(HEX[i][1]+HEX[(i+1)%6][1])/2];
function fth(i)=atan2(HEX[(i+1)%6][1]-HEX[i][1], HEX[(i+1)%6][0]-HEX[i][0]);   // face direction
function sc(z)=1 + (TOP_SCALE-1)*z/H;                                          // taper at height z
function v2dot(a,b)=a[0]*b[0]+a[1]*b[1];
function flen(i)=norm(HEX[(i+1)%6]-HEX[i]);
function fdir(i)=(HEX[(i+1)%6]-HEX[i])/flen(i);
function fapo(i)=HEX[i][0]*fdir(i)[1] - HEX[i][1]*fdir(i)[0];                  // centre to face
function ftilt(i)=atan(fapo(i)*(TOP_SCALE-1)/H);                               // face lean
// along-face coordinate (0 = face midpoint at z=0) of the two face ends at height z
function uA(i,z)=v2dot(HEX[i],fdir(i))*sc(z)       - v2dot(fmid(i),fdir(i));
function uB(i,z)=v2dot(HEX[(i+1)%6],fdir(i))*sc(z) - v2dot(fmid(i),fdir(i));
function uC(i,z)=(uA(i,z)+uB(i,z))/2;

module hex2d(poly,r){ offset(r=r) offset(delta=-r) polygon(poly); }
module hexfrustum(poly,off,z0,z1){
  hull(){
    translate([0,0,z0]) linear_extrude(0.01) offset(delta=off) hex2d(poly,EDGE_R);
    translate([0,0,z1]) linear_extrude(0.01) offset(delta=off) hex2d(scl(poly,TOP_SCALE),EDGE_R);
  }
}
// one horizontal slice of the outer surface at height z, offset by off
module hexslice(z,off){ translate([0,0,z]) linear_extrude(0.01)
  offset(delta=off) hex2d(scl(HEX, sc(z)), EDGE_R); }

// face-aligned rounded rectangle (w along the face, h vertical) through the wall
module face_cut(i,zc,w,h,rr=1){
  m=fmid(i);
  translate([m[0]*sc(zc),m[1]*sc(zc),zc]) rotate([0,0,fth(i)])
    rotate([90,0,0]) linear_extrude(8,center=true)
      offset(r=rr) square([w,h],center=true);
}
// frame lying in the sloping outer face i: x along it, z' up the slope, +y' into the wall
module in_face(i){ translate(fmid(i)) rotate([0,0,fth(i)]) rotate([ftilt(i),0,0]) children(); }

// interior frame: centred on the lens, square to the front face
//   local +x = along the front face, local -y = toward the front face
module in_frame(){ translate(CAM_OFFSET) rotate([0,0,fth(CAM_FACE)]) children(); }

// ============================================================
// parts
// ============================================================
module shell(){
  difference(){
    union(){
      hexfrustum(HEX,0,0,H);
      translate([0,0,H]) linear_extrude(RIM_H) hex2d(scl(HEX,TOP_SCALE),EDGE_R);   // sloped rim
    }
    hull(){ hexslice(WALL,-WALL); hexslice(H-LIP_H,-WALL); }       // cavity: outer minus WALL
    translate([0,0,H-LIP_H-0.01]) linear_extrude(LIP_H+1)          // lip opening
      polygon(scl(HEX, (LIP_W/2)/BASE_APO));
    hull(){                                                        // slope of the rim
      translate([0,0,H]) linear_extrude(0.001) polygon(scl(HEX, (LIP_W/2)/BASE_APO));
      translate([0,0,H+RIM_H]) linear_extrude(0.01) hex2d(scl(HEX, (RIM_APO-RIM_TIP)/BASE_APO), 1);
    }
  }
}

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

module front_hole(){ face_cut(FRONT_FACE, OPENING_Z, OPENING_W-2*OPENING_R, OPENING_H-2*OPENING_R, OPENING_R); }

// V-pattern grille for face i: left and right halves lean opposite ways and
// converge toward the lens end; cut in the plane of the sloping face
module vgrille2d(i){
  w0 = VENT_Z0/cos(ftilt(i));  w1 = VENT_Z1/cos(ftilt(i));
  z0 = VENT_Z0;                z1 = VENT_Z1;
  L = [[uA(i,z0)+VENT_EDGE,w0],[uC(i,z0)-VENT_GAP/2,w0],[uC(i,z1)-VENT_GAP/2,w1],[uA(i,z1)+VENT_EDGE,w1]];
  R = [[uC(i,z0)+VENT_GAP/2,w0],[uB(i,z0)-VENT_EDGE,w0],[uB(i,z1)-VENT_EDGE,w1],[uC(i,z1)+VENT_GAP/2,w1]];
  cx = uC(i,(z0+z1)/2); cy = (w0+w1)/2; p = VENT_SLOT + VENT_BAR;
  offset(r=VENT_SLOT/2-0.05) offset(delta=-(VENT_SLOT/2-0.05)) {   // round the ends, drop slivers
    intersection(){ polygon(L);
      translate([cx,cy]) rotate(VENT_ANG)  for(k=[-12:12]) translate([k*p,0]) square([VENT_SLOT,200],center=true); }
    intersection(){ polygon(R);
      translate([cx,cy]) rotate(-VENT_ANG) for(k=[-12:12]) translate([k*p,0]) square([VENT_SLOT,200],center=true); }
  }
}
// cut only through the wall, so nothing inside is touched
module vents(){
  for(i=VENT_FACES) in_face(i)
    translate([0,2.4,0]) rotate([90,0,0]) linear_extrude(3.6) vgrille2d(i);
}

module notches(){
  for(n=NOTCHES){
    i=n[0]; t=n[1]/(flen(i)*TOP_SCALE);
    P = (HEX[i] + t*(HEX[(i+1)%6]-HEX[i]))*TOP_SCALE;
    translate([P[0],P[1],H-NOTCH_DEPTH]) rotate([0,0,fth(i)])
      translate([-NOTCH_W/2,-6,0]) cube([NOTCH_W,12,NOTCH_DEPTH+RIM_H+1]);
  }
}

module cam_case_v2(){
  difference(){
    union(){
      shell(); camera_seat();
      intersection(){ retention(); hexfrustum(HEX,-0.5,0,H); }   // never poke through the walls
    }
    lens_hole(); front_hole(); vents(); notches();
  }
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

cam_case_v2();
mock();
