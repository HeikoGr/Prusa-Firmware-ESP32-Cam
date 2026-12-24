# PrusaConnect ESP32-CAM

Firmware for ESP32 camera boards that sends photos of your 3D printer to [Prusa Connect](https://connect.prusa3d.com).
This fork continues Sam Lovick's variant for the **Seeed Studio XIAO ESP32-S3 Sense** with an **OV5640** autofocus
camera (see [Credit](#credit-and-license)). It brings his work up to date with the current Prusa release **1.1.4**
and adds **live video in Prusa Connect and the Prusa app**, security fixes and many other features.

Sam Lovick's variant was **featured on Hackaday:**
[Camera Upgrades For 3D Printers](https://hackaday.com/2026/11/25/camera-upgrades-for-3d-printers/) (25 Nov 2026).

## Features

- **Live video** in Prusa Connect and the Prusa app (WebRTC, H.264, 320×240), on the XIAO ESP32-S3 Sense
- Photos to Prusa Connect at a set interval, MJPEG stream in the local network for up to three viewers
- OV5640 autofocus, digital zoom with pan/tilt, exposure lock, fine image tuning, settings presets
- Timelapse video (MJPEG-AVI) on the microSD card, optionally started and stopped with each print over PrusaLink
- File management and recovery of the microSD card on the device
- External temperature and humidity sensor (DHT22/DHT11)
- Web interface, web API and serial console; security fixes (see [Security](doc/security.md))

All changes are listed with dates in the [changelog](ESP32_PrusaConnectCam/CHANGELOG.md) (version `1.1.4-xiao-ov5640.NN`).

## Which file for my board?

Download the files from the [latest release](../../releases/latest).

| Board | Live video | Release file (web update) | Board guide |
|---|---|---|---|
| Seeed Studio XIAO ESP32-S3 Sense | **Yes** | `XIAO_ESP32S3_WebRTC_<version>_web-update.bin` | [guide](doc/XIAO_ESP32S3/README.md) |
| Ai-Thinker ESP32-cam | No | `ESP32_PrusaConnectCam.ino.bin` | [guide](doc/AI_Thinker-ESP32-cam/README.md) |
| ESP32-S3-EYE 2.2 | No | `ESP32S3_EYE22.bin` | [guide](doc/ESP32-S3-EYE-22/README.md) |
| Freenove ESP32-Wrover cam | No | `ESP32_WROVERDEV.bin` | [guide](doc/ESP32-Wrover-dev/README.md) |
| Freenove ESP32-S3-Wroom | No | `ESP32-S3-WROOM_FREENOVE.bin` | [guide](doc/Freenove%20ESP32-S3-Wroom/README.md) |
| ESP32-S3-CAM | No | `esp32-s3-cam.bin` | [guide](doc/ESP32-S3-CAM/README.md) |
| M5Stack Unit CamS3 | No | `ESP32-M5-Unit-CamS3.bin` | [guide](doc/M5-Unit-CamS3/README.md) |
| M5Stack Timer Camera | No | `M5STACK_TIMERCAM.bin` | [guide](doc/M5Stack-TimerCamera/README.md) |
| ESP32-S3-DEV-CAM | No | in progress, no file | [guide](doc/ESP32-S3-DEV-CAM/README.md) |

- This fork is tested on the **XIAO ESP32-S3 Sense with OV5640**. The files for the other boards are built from the
  same source, but they are not tested on hardware here.
- **Live video only works on the XIAO.** The classic ESP32 boards cannot run the H.264 encoder. The other ESP32-S3
  boards would each need their own build setup. See [Video](doc/video.md#webrtc).
- For a first installation over USB, each board needs the `.zip` file of the release (XIAO with live video:
  `*_usb-flash-0x0.bin`). See [Installation](doc/installation.md).

## Printable case for the Prusa Core One

[<img src="hardware/core-one-case/images/assembled.png" alt="Rendering of the closed camera case with its magnet holder" height="300">](hardware/core-one-case/README.md)
[<img src="hardware/core-one-case/images/boards-in-case.png" alt="Rendering of the open case with the XIAO, heatsinks and camera inside" height="300">](hardware/core-one-case/README.md)

A case for the XIAO ESP32-S3 Sense with OV5640. It snaps onto a holder that sits in a corner of the printer with three
magnets. The boards and the camera click in, heatsinks have room, and the USB-C and microSD sockets stay accessible.

**[Case, STL files and instructions](hardware/core-one-case/README.md)**

## Quick start

1. **Flash the firmware:** over USB for a new board, or with **Update from File** in the **System** tab for a camera
   that already runs this firmware. See [Installation](doc/installation.md).
2. **Connect to the camera:** it opens the Wi-Fi `ESP32_camera_<UID>` (password `12345678`). Open http://192.168.0.1.
3. **Wi-Fi tab:** enter your Wi-Fi network and click **Save & Connect**.
4. **Prusa Connect:** add a new "other camera" to your printer and copy its token. Enter the token in the **Camera** tab.
5. **Set a login password** in the **Authentication** tab (default admin:admin).

The full guide with screenshots: [Setup](doc/setup.md).

> [!TIP]
> Use a **high-endurance** microSD card (the kind sold for dash cams), formatted FAT32 with the
> [SD Card Formatter](https://www.sdcard.org/downloads/formatter/). See [Hardware tips](doc/hardware.md#sd_card).

## Documentation

| Topic | Contents |
|---|---|
| [Installation](doc/installation.md) | Release files, web update, flashing over USB or in the browser, building from source |
| [Setup](doc/setup.md) | Prusa Connect, service AP, the web interface tab by tab, factory reset, status LED |
| [Video](doc/video.md) | MJPEG stream, live video over WebRTC (also over mobile data) |
| [Web API and serial console](doc/api.md) | All HTTP commands, serial commands |
| [Hardware tips](doc/hardware.md) | What each board has, microSD card, protective film and cooling, manual focus, DHT22/DHT11 sensor |
| [Camera case for the Core One](hardware/core-one-case/README.md) | Parametric OpenSCAD case and magnet holder for the XIAO with OV5640, printing and fitting |
| [Logs and troubleshooting](doc/troubleshooting.md) | Logs, crash dumps, common problems |
| [Security](doc/security.md) | Login, blocked requests, what is protected and what is not |
| [ESP-IDF build](idf/README.md) | The build with live video: setup, partitions, crash analysis |
| [Changelog](ESP32_PrusaConnectCam/CHANGELOG.md) | Every change of this fork |

## Credit and license

- **Sam Lovick** started this variant: the XIAO ESP32-S3 Sense + OV5640 firmware up to version
  `1.1.2-xiao-ov5640.44` comes from his repository
  [SamLovick/Prusa-Firmware-ESP32-Cam](https://github.com/SamLovick/Prusa-Firmware-ESP32-Cam) (branch
  `xiao-esp32s3-ov5640`), which this fork continues. His variant was based on Prusa 1.1.2; this fork brought it up to
  date with Prusa 1.1.3 (version `.47`) and 1.1.4 (version `.52`), in addition to its own changes. Later changes from that repository (up to
  `1.1.2-xiao-ov5640.50`) are adapted in `.57` and `.58`, see the changelog. Write-ups:
  [the firmware](https://lovickconsulting.com/2026/11/09/prusa-connect-camera-core-one-esp32-s3-ov5640/) and
  [the Core One camera case](https://lovickconsulting.com/2026/12/13/core-one-camera-case-v2-parametric-openscad/).
- **Camera case for the Prusa Core One:** Sam Lovick's parametric OpenSCAD case on
  [Printables](https://www.printables.com/model/1907185-esp32-camera-mod-for-core-one-6x4-mm-magnets-and-d), a remix
  of KeepTheBOX's [ESP32 Camera Mod for CORE One](https://www.printables.com/model/1193119-esp32-camera-mod-for-core-one)
  (CC BY-NC-SA, like the original).
  The changed version for this fork is in [hardware/core-one-case](hardware/core-one-case/README.md), also CC BY-NC-SA.
- **Original firmware:** [prusa3d/Prusa-Firmware-ESP32-Cam](https://github.com/prusa3d/Prusa-Firmware-ESP32-Cam)
  (base version 1.1.4) by Miroslav Pivovarsky and the contributors of the Prusa repository.

The firmware is licensed **GPL-3.0** (see [LICENSE](LICENSE)). The files in `hardware/core-one-case` are not: they are
**CC BY-NC-SA 4.0**. This project is not affiliated with or endorsed by
Prusa Research.
