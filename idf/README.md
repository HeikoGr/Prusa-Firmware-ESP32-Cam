# ESP-IDF build of the camera firmware (XIAO ESP32-S3 Sense) with live video over WebRTC

The sketch `../ESP32_PrusaConnectCam` is compiled unchanged as an ESP-IDF project. The Arduino core `esp32:esp32` 4.0.0 is an
ESP-IDF component (`espressif/arduino-esp32`). The reason is the own sdkconfig: the prebuilt configuration of the Arduino core
has no DTLS-SRTP, does not keep the peer certificate and has small CPU caches. All of them are needed for WebRTC and the H.264
encoder.

- `sdkconfig.arduino`: the sdkconfig of the Arduino core 4.0.0 for the ESP32-S3 (the base, the same behaviour as the arduino-cli build)
- `sdkconfig.defaults`: the changes: XIAO board (8 MB QIO flash, OPI PSRAM), partitions of `default_8MB` (web update and
  configuration are kept), 240 MHz, larger caches, DTLS-SRTP, TLS buffers in the PSRAM
- `CMakeLists.txt`: defines `WEBRTC_IDF_BUILD` (`mcu_cfg.h`: `WEBRTC_ENABLE`, `FW_VERIFY_ROLLBACK_LATER`) and the defines of
  arduino-cli for the XIAO
- `components/libpeer`: WebRTC (sepfy/libpeer, vendored, changes in its README)
- `components/arduino_libs`: the Arduino libraries of the sketch, copied by `setup-libs.sh` (the same versions as `fw_build.sh`)
- esp_h264 (H.264 software encoder) comes from `../experiments/h264-test/components/esp_h264` (`setup-esp_h264.sh` there)

The arduino-cli build (`fw_build.sh`) is unchanged and has no WebRTC.

## Build

```
. ~/esp/esp-idf-v6.1.1/export.sh
../experiments/h264-test/setup-esp_h264.sh        # once
ARDUINO_LIBS=<folder with the installed libraries> ./setup-libs.sh   # once, default ../libraries (fw_build.sh)
idf.py set-target esp32s3 build
```

The firmware for the web update is `build/ESP32_PrusaConnectCam.bin`.

`dependencies.lock` is committed: it fixes the versions of the managed components (e.g. `espressif/esp32-camera`), a new
checkout builds with the tested versions. `idf.py update-dependencies` takes newer versions; test before committing the lock.

Keep `build/ESP32_PrusaConnectCam.elf` of each firmware that runs on a camera: the crash dump in the log (see below) is
resolved with it.

The web update writes the firmware, the camera starts it after a reboot (`/action_reboot` or the System tab). The
first line of `/get_logs` after the start shows the ELF id (`ELF xxxxxxxxx`) of the running firmware; the build date there
can be the one of an earlier build.

## Live video

See `mcu_cfg.h` (WEBRTC CFG) and `src/webrtc/webrtc.cpp`. Prusa Connect / the Prusa app sends a WebRTC request over
Socket.IO, the camera answers with the offer. During the session the sensor runs in YUV 320x240 (12 fps H.264, at most
300 kbit/s); the photo for Prusa Connect, the MJPEG stream and the photos on the SD card come from the same frames (software
JPEG, 320x240), the timelapse video skips these frames. After the session the camera returns to the configured resolution.
`/status` shows the state under `webrtc`.

Connection: host candidates IPv4 and IPv6, srflx over the STUN server of the request. Over mobile data the video needs the
TURN relay of the Prusa app (see [`doc/video.md`](../doc/video.md#webrtc)). The TURN client of the camera is built in but off
(`WEBRTC_TURN_ENABLE`, `WEBRTC_TURN_FALLBACK`): Prusa gives the camera and the app the same credentials and answers the
camera with 486 (allocation quota reached).

## Crash dump

The core dump is written to the partition `coredump`. At the next start the log has its summary (`Crash dump: task ...,
PC ..., ELF ...` and `Crash backtrace: ...`); afterwards the dump is erased. Resolve the addresses with the ELF of the
crashed build (the ELF id must match):

```
xtensa-esp32s3-elf-addr2line -pfiaC -e build/ESP32_PrusaConnectCam.elf 0x4037c95a 0x42181e05 ...
```

## Safety of the update

A new firmware is marked as valid only after 60 s with the WiFi connection (`FW_VERIFY_ROLLBACK_LATER`). A crash before, or no
WiFi within 10 minutes, starts the previous firmware again (bootloader rollback).
