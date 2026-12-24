# Camera case for the Prusa Core One

Printable case for the **Seeed XIAO ESP32-S3 Sense with OV5640**, plus a holder that sits in a corner of the printer
with three magnets. Case and holder snap together. All parts are parametric OpenSCAD files, ready-made STL files are
included.

<img src="images/assembled.png" width="45%"> <img src="images/boards-in-case.png" width="45%">

**Contents:** [Files](#files) · [What you need](#what-you-need) · [Quick start](#quick-start) ·
[Printing](#printing) · [Fitting it to your parts](#fitting-it-to-your-parts) · [Assembly](#assembly) ·
[If something does not fit](#if-something-does-not-fit) · [How the joint works](#how-the-joint-works) ·
[Changes to the original](#changes-to-the-original) · [Credit and licence](#credit-and-licence)

## Files

![The four printed parts](images/parts.png)

| Part | OpenSCAD | STL | Filament (PETG, about) |
|---|---|---|---|
| Test rig: do the boards and the camera click in? | [scad](cam_case_v2_testrig.scad) | [stl](stl/cam_case_v2_testrig.stl) | 4 g |
| Fit ring: does the holder snap into the case? | [scad](cam_holder_fitring.scad) | [stl](stl/cam_holder_fitring.stl) | 5 g |
| Case | [scad](cam_case_v2.scad) | [stl](stl/cam_case_v2.stl) | 14 g |
| Holder | [scad](cam_holder.scad) | [stl](stl/cam_holder.stl) | 14 g |

The STL files are exported from the OpenSCAD files with the default values. Each OpenSCAD file stands alone.

## What you need

- Seeed XIAO ESP32-S3 Sense (with its camera and SD card board) and an OV5640 camera
- Wi-Fi antenna, microSD card and USB-C cable
- 3 disc magnets, 6 x 4 mm
- Recommended: a heatsink on the camera and one or two on the XIAO. The default values are for
  - a camera that is 12 mm high including its heatsink,
  - heatsinks on the XIAO that are about 10.4 mm wide and 9 mm high, glued on centred.

## Quick start

1. Measure your parts and compare them with the [default values](#fitting-it-to-your-parts).
2. If they match, print the two test parts from the STL files. Otherwise change the values in the OpenSCAD files first.
3. Click the boards and the camera into the test rig.
4. Print the case, then try the fit ring in it.
5. Print the holder, press in the magnets and assemble everything.

## Printing

These settings were used for a print that fitted (case and holder together, under 2 hours on a Core One):

| Setting | Value |
|---|---|
| Material | PETG, 250 °C nozzle, 85 °C bed |
| Nozzle, layer height | 0.4 mm, 0.2 mm |
| Profile | 0.20mm STRUCTURAL, 2 perimeters, 15 % infill |
| Orientation | As in the STL: case with the lens side down, holder with the plug down |
| Supports | None |

- **Material:** use the temperatures of your own filament. ASA should work too. Do not use PLA for the finished parts:
  it softens at about 55-60 °C, which an enclosed chamber can reach.
- **Supports:** the slicer may suggest some for the case, for example at the top of the large opening. The print above
  worked without. For the holder, set the overhang threshold to 45° if supports still appear.
- **Shrinkage:** there are no separate dimensions for PETG. Print case and holder in the same material, then both shrink
  alike and the joint keeps its fit.
- **Clean up:** remove strings from the slots of the pegs and at the lip of the case before you test
  the fit.

## Fitting it to your parts

Only the values at the top of each file are meant to be changed. OpenSCAD shows them in the Customizer. They are real
sizes in millimetres: enter what the calipers show. Everything under `[Hidden]` is fixed design.

![What to measure](images/measure.png)

**Case and test rig**

| Value | Default | What it is |
|---|---|---|
| `CAMERA_W` | 8.6 | Width of the camera housing |
| `CAMERA_H` | 12.0 | Height of the camera including its heatsink |
| `PCB_GAP` | 3.0 | Gap between the boards: top of the lower one to underside of the XIAO, pressed together firmly |
| `HEATSINK_W` | 10.4 | Width of the heatsink on the XIAO |
| `CAMERA_GRIP` | 0.10 | How tightly the seat grips the camera, per side |
| `UNDER_AIR` | 3.0 | Air between the camera heatsink and the lower board |
| `LIP_W` | 50.4 | Inside width of the case at its lip (not in the test rig) |

**Holder and fit ring**

| Value | Default | What it is |
|---|---|---|
| `MAGNET_DIA`, `MAGNET_THK` | 6.0, 4.0 | Size of the magnets (holder only) |
| `LATCH_HOOK` | 0.20 | How far the bead hooks behind the lip of the case, per side |
| `LATCH_LEN` | 24 | Length of the bead on each of the six sides |
| `LIP_W` | 50.4 | Same value as in the case |

Things to watch:

- **Height:** `CAMERA_H` + `UNDER_AIR` + `PCB_GAP` + height of the XIAO heatsink must stay below 28 mm. Otherwise the
  heatsink touches the holder. With the default values it is 27 mm. Lower `UNDER_AIR` if you need room.
- **Heatsink not centred:** double the larger distance from the middle of the board to the edge of the heatsink and use
  that as `HEATSINK_W`. Up to about 13 mm there is still enough left of the back wall to hold the corners of the board.
- **After a test print** copy your values into the full part. The names are the same.
- **Export:** render with F6, then F7 for the STL. In the slicer, check the orientation given above.

## Assembly

<img src="images/exploded.png" width="70%">

1. **Magnets:** press them into the three pockets of the holder. If one is loose, use a drop of glue. The hole behind
   each pocket lets you push the magnet out again.
2. **Camera:** remove the protective film. Press the camera into its seat with the lens in the hole.
3. **Antenna:** plug it into the XIAO and turn the cable to the side, so that it runs through the gap between the side
   peg and the back wall.
4. **Boards:** plug both boards together firmly. Press them straight down from the open end, with the USB socket towards
   the large opening, until both boards click in. The two back corners of the XIAO are held next to the heatsink.
5. **Antenna cable:** lead it out through the notch in the rim of the case.
6. **Holder:** turn it so that its slot lines up with the notches in the rim, then press it on until it clicks.

<img src="images/back-wall.png" width="45%">

*The back wall has a window for a heatsink that is glued flush to the back edge of the XIAO.*

## If something does not fit

| Problem | Change |
|---|---|
| The XIAO does not click in, the lower board does | Measure `PCB_GAP` again, it is probably too small |
| The boards click in but rattle | `PCB_GAP` is probably too large |
| The camera is loose | `CAMERA_GRIP` to 0.20 |
| The camera does not go in | `CAMERA_GRIP` to 0.03, and check `CAMERA_W` |
| The heatsink touches the back wall | `HEATSINK_W` larger |
| The heatsink touches the holder | `UNDER_AIR` smaller |
| Case and holder come apart too easily | `LATCH_HOOK` to 0.25. More does not help, see below. |
| Case and holder are too hard to join | `LATCH_LEN` to 18 first, then `LATCH_HOOK` to 0.15 |

For a much stronger latch, make the lip itself larger: `LIP_W = 50.0` in the case, the holder and the fit ring, and
`LATCH_HOOK = 0.30`. Then both parts have to be printed again. This variant has only been checked in the computer model.

## How the joint works

![Cross-section of the joint before and after the change](images/joint-before-after.png)

**Before:** the plug of the holder was a straight hexagon, 50.75 mm wide. The case is 50.4 mm wide at its lip and gets
narrower behind it, to about 49.4 mm at the end of the plug. The two parts overlapped by up to 1.4 mm (red), so more
clearance in the slicer could not fix it.

**Now:** the plug has a groove for the lip and follows the wall of the case with 0.15 mm play per side. The joint is
sloped by 55°, so the holder prints without supports.

<img src="images/latch.png" width="48%"> <img src="images/holder-latch.png" width="48%">

The bead on the holder hooks behind the lip of the case by `LATCH_HOOK` and presses lightly against the wall. That is
also the limit: with a larger `LATCH_HOOK` the bead mostly presses harder against the wall and hardly reaches further
behind the lip.

## Changes to the original

- Holder rebuilt as a parametric model instead of a mesh, with a groove and a latch for the lip of the case
- Sloped joint between case and holder, so the holder prints without supports
- Window in the back wall for a heatsink glued to the back edge of the XIAO
- No snap bump on the back wall between the boards, it would hit the board-to-board connector
- Small beads that grip the camera in its seat
- Few adjustable values, all in real millimetres

## Credit and licence

Based on Sam Lovick's
[parametric case](https://www.printables.com/model/1907185-esp32-camera-mod-for-core-one-6x4-mm-magnets-and-d)
([write-up](https://lovickconsulting.com/2026/12/13/core-one-camera-case-v2-parametric-openscad/)), a remix of
[ESP32 Camera Mod for CORE One](https://www.printables.com/model/1193119-esp32-camera-mod-for-core-one) by KeepTheBOX.

Licence: [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/), as the originals, for all files in this
folder. This differs from the firmware, which is GPL-3.0.
