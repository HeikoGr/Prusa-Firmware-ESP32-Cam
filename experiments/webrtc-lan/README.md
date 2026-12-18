# WebRTC test in the LAN (XIAO ESP32-S3 Sense + OV5640)

Camera (YUV422, 320x240, OV5640 PLL 48/16 MHz) -> software H.264 (esp_h264 / openh264, 12 fps, GOP 12, 300 kbit/s)
-> WebRTC (libpeer, DTLS-SRTP) -> browser in the same network. No STUN/TURN, only host candidates.

Test image for the web update of the camera firmware, like `../h264-test`: not marked as valid, every reboot (also a
crash, no WiFi after 60 s, 60 min after the start, or `/reboot`) returns to the previous firmware. The WiFi credentials
are only read from the NVS of the camera firmware.

- `http://<ip>/` page with the video, "Start" / "Stop" and the statistics of both sides
- `GET /offer` SDP offer of the camera (a new peer connection), `POST /answer` SDP answer of the browser, `GET /hangup`
- `/status` (JSON), `/log`, `/reboot`

Build (ESP-IDF v6.1.1): `../h264-test/setup-esp_h264.sh` once (creates `../h264-test/components/esp_h264`), then
`idf.py build`. `components/libpeer`: see its README.md (vendored, small changes for ESP-IDF 6 / mbedtls 4).
