# H.264 test (ESP-IDF 6.1.1)

Can the XIAO ESP32-S3 Sense with the OV5640 encode H.264 fast enough for the WebRTC
live view of Prusa Connect (requested: 640x480, 12 fps)?

Camera (YUV422) -> software H.264 encoder `espressif/esp_h264` (openh264), for
320x240, 480x320 and 640x480, input YUYV and I420, one or two encoder threads,
15 s each, CPU 240 MHz. Log of the run: `http://<ip>/log`.

Run 1 (default caches 16/32 KB, one thread): 320x240 at 6.6-6.8 fps, encoder
137-143 ms per frame; 640x480 did not start (encoder init: no memory / argument).

## Build

    . ~/esp/esp-idf-v6.1.1/export.sh
    ./setup-esp_h264.sh   # once: components/esp_h264 with esp_h264-tune.patch
    idf.py build          # build/h264_test.bin

`components/esp_h264` is `espressif/esp_h264` 1.5.2 with hooks for the tests
(`esp_h264_enc_sw_tune`): openh264 threads and slices, adaptive quantization,
I420 cache in internal RAM. The caches are 32 KB instruction / 64 KB data with
64 B lines (`sdkconfig.defaults`), as in wifi-cam-proxy.

## Use

1. Install `build/h264_test.bin` with the web update of the camera firmware.
2. `http://<ip>/` shows the results, `http://<ip>/h264?n=0..3` the H.264 streams.
3. Back: `http://<ip>/reboot`. The image is not marked as valid, every reboot
   (also a crash, no WiFi for 60 s, or 30 min after the start) starts the
   previous firmware again (bootloader app rollback).

The WiFi credentials are read from the configuration of the camera firmware
(NVS `eeprom`), nothing is written there.
