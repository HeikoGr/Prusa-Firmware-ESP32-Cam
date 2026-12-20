# Video

[← Back to the overview](../README.md)

- [MJPEG stream in the local network](#stream)
- [Live video in Prusa Connect and the Prusa app (WebRTC)](#webrtc)

<a name="stream"></a>
## MJPEG stream in the local network

The stream is available at **http://IP/stream.mjpg**. On the web page, **Start stream** shows it in place of the photo.

- Up to **three streams** can run at the same time, e.g. in several browser windows. They share the frames of the
  camera, so each gets at most the frame rate of the camera. Over a weak Wi-Fi connection each additional stream makes
  all of them slower.
- The resolution is set in the **Camera** tab (**Stream resolution**). A smaller one runs smoother.
- Photos keep the photo resolution. If the two differ, the stream pauses for about a second for each photo.

<a name="webrtc"></a>
## Live video in Prusa Connect and the Prusa app (WebRTC)

**Only on the XIAO ESP32-S3 Sense with the live video build** (`XIAO_ESP32S3_WebRTC_*` in the release, built in
[`idf/`](../idf/README.md)).

The camera reports the feature `WebRtc` to Prusa Connect. The live view in Prusa Connect and in the Prusa app then plays
H.264 video over WebRTC: 320×240, 12 fps, software encoder. One viewer at a time.

During the live video, the photo for Prusa Connect, the MJPEG stream and the photos on the microSD card are 320×240.
Afterwards the camera returns to the configured resolution; the switch takes about 1 s.

### Connection

- **Same network (Wi-Fi):** the connection is direct and starts in about a second.
- **Mobile data:** the phone and the camera cannot reach each other directly (carrier NAT, also over IPv6). The video
  runs over a TURN relay of Prusa, which the app requests. Prusa seems to allow one relay per account at a time: shortly
  after a stream the first request often gets none. The app asks again after about 20–40 s and then connects. The camera
  cannot request a relay of its own (Prusa answers 486, allocation quota reached).

### Diagnostics

- `/status` shows the state under `webrtc`: state, fps, kbit/s, free internal RAM, IPv6 self test.
- The log has the details of each request and the ICE checks every 5 s.

Settings: `WEBRTC_*` in `ESP32_PrusaConnectCam/mcu_cfg.h`.

### Why only the XIAO?

- The video needs the H.264 encoder `esp_h264`. It exists only for the ESP32-S3 and ESP32-P4. The classic ESP32 boards
  (Ai-Thinker, Wrover, M5Stack Timer Camera) cannot run it.
- The live video build is set up for the XIAO (flash, PSRAM, USB, pins). The other ESP32-S3 boards would each need their
  own setup and tests on the hardware. Their Arduino builds also use a smaller app partition (1.9 MB) than the live video
  build needs (2.2 MB), so the switch would need a new installation over USB.
