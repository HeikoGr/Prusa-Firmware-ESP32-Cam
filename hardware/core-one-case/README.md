# Camera case for the Prusa Core One

Parametric OpenSCAD case for the **Seeed XIAO ESP32-S3 Sense with OV5640**, plus the holder that sits in a corner of
the printer with three magnets.

| File | Part |
|---|---|
| `cam_case_v2_testrig.scad` | Test print: do the boards and the camera click in? |
| `cam_holder_fitring.scad` | Test print: does the holder snap into the case? |
| `cam_case_v2.scad` | The case |
| `cam_holder.scad` | The magnet holder (three 6 x 4 mm disc magnets) |

Each file stands alone. Open it in OpenSCAD, render with F6 and export the STL with F7.

## Fitting it to your parts

All values in the numbered sections (also shown in the Customizer) are real sizes in millimetres. Measure your parts
and enter what the calipers show. The most important ones:

| Value | Measure |
|---|---|
| `PCB_GAP` | Gap between the two boards, top of the lower one to underside of the XIAO |
| `CAMERA_W`, `CAMERA_H` | Width of the camera housing, height of the camera with its heatsink |
| `HEATSINK_W`, `HEATSINK_X` | Width of the heatsink on the XIAO, and how far it sits off centre |

- **Raising `PCB_GAP`** lifts the heatsink towards the holder. From about 3.5 mm on, lower `UNDER_AIR` to 2.0.
- **`RIM_IN_W`, `LIP_W` and `LIP_H`** must be the same in the case, the holder and the fit ring.
- **Values from a test print** must be copied to the full part. The names are the same.
- **Latch between case and holder:** `LATCH_HOOK` and `LATCH_LEN`, larger holds stronger. For a much stronger latch use
  `LIP_W = 50.0` in all files that have it, and `LATCH_HOOK = 0.30`.

## How the case and the holder fit together

![Cross-section of the joint before and after the change](images/joint-before-after.png)

**Before:** the plug of the holder was a straight hexagon, 50.75 mm wide. The case is 50.4 mm wide at its lip and gets
narrower behind it, to about 49.4 mm at the end of the plug. The two parts overlapped by up to 1.4 mm (red), so more
clearance in the slicer could not fix it.

**Now:** the plug has a groove for the lip and follows the wall of the case with 0.15 mm play per side (`PLUG_PLAY`).

![Cross-section of the latch](images/latch.png)

The bead of the holder hooks behind the lip of the case by `LATCH_HOOK` and presses lightly against the wall. The
drawings show the default values. If a changed part does not fit, compare a cross-section like this first.

## Printing

- Print the two test parts first.
- **Material:** PETG or ASA. PLA softens at about 55-60 °C, which an enclosed chamber can reach.
- **Orientation:** as modelled.
- **Supports:** the case needs them. The holder does not. If the slicer still adds some to the holder, set the
  overhang threshold to 45° or switch supports off.

## Changes to the original

- Holder rebuilt as a parametric model instead of a mesh, with a groove and a latch for the lip of the case
- Sloped joint between case and holder, so the holder prints without supports
- Window in the back wall for a heatsink glued to the back edge of the XIAO
- Small beads that grip the camera in its seat
- All adjustable values in real millimetres

## Credit and licence

Based on Sam Lovick's
[parametric case](https://www.printables.com/model/1907185-esp32-camera-mod-for-core-one-6x4-mm-magnets-and-d)
([write-up](https://lovickconsulting.com/2026/12/13/core-one-camera-case-v2-parametric-openscad/)), a remix of
[ESP32 Camera Mod for CORE One](https://www.printables.com/model/1193119-esp32-camera-mod-for-core-one) by KeepTheBOX.

Licence: [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/), as the originals. This differs from the
firmware, which is GPL-3.0.
