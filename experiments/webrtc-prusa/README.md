# WebRTC test with Prusa Connect (ESP-IDF test firmware)

XIAO ESP32-S3 Sense + OV5640: camera 320×240 → H.264 (esp_h264, software) → WebRTC (libpeer) → Prusa Connect / Prusa app.
Based on `../webrtc-lan`; the signaling runs over the Socket.IO server of Prusa Connect instead of the local web page.

## Flow

1. The firmware reads WiFi, token and fingerprint **read-only** from the NVS of the camera firmware (blob `eeprom`:
   fingerprint at 1, token at 81, each with a length byte, see `mcu_cfg.h`).
2. Websocket (TLS, certificate bundle) to `wss://camera-signaling.prusa3d.com/socket.io/?EIO=4&transport=websocket`,
   Engine.IO open → `40` → `camera_authentication` → after the OK: `features` (with `WebRtc`) and `status`
   (WebRTC mode ON / running, video SD).
3. `trigger`: get_status / get_features / get_protocol_information are answered, start_device_reboot restarts (= back
   to the previous firmware). Settings and `configuration` are refused with code 103 (camera busy), nothing is saved.
4. `webrtc` REQUEST of the browser/app: the camera creates the offer (only the STUN servers of the request; libpeer
   cannot use a TURN relay itself, the browser uses its own TURN relay) and sends the OFFER with the same request_id,
   the full SDP in `sdp.candidate`, mid `0`. ANSWER → remote description, CANDIDATE (`a=candidate:...`, trickled) →
   added to the running checks. `webrtc_stream_status` STOP ends the session. One viewer at a time: a new REQUEST
   replaces the session.

Reused from the camera firmware (not copied, `components/prusa_proto`): `src/socketio/sio_packet.*`, `sio_pb.*`,
`src/nanopb`, `src/protobuf/prusa_cam.pb.*`. libpeer and the encoder come from `../webrtc-lan/components` and
`../h264-test/components`.

## Test

- Install `build/XIAO_ESP32S3_webrtc-prusaN_web-update.bin` with the web update of the camera. The image is not marked
  as valid: every reboot returns to the previous firmware (also after 60 min, a crash, or 60 s without WiFi).
- Open the camera in Prusa Connect or the Prusa app and press play.
- `http://<ip>/status` (JSON with the counters of the signaling under `prusa`), `/log`, `/reboot`.

## Build

```
. ~/esp/esp-idf-v6.1.1/export.sh
../h264-test/setup-esp_h264.sh     # once, creates ../h264-test/components/esp_h264
idf.py set-target esp32s3 build
```
