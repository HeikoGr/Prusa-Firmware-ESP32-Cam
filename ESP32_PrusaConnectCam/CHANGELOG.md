# Changelog

Custom variant of the **Prusa ESP32 PrusaConnect Camera** firmware.

- **Upstream base:** `SW_VERSION 1.1.4` (from the Prusa3D GitHub repository).
  This value is left unchanged because it is reported to Prusa Connect and
  identifies the base firmware.
- **Variant identifier:** `FW_VARIANT_VERSION` in `mcu_cfg.h`. Bump the trailing
  number every time you make a change, and add an entry below.
- Target hardware: **Seeed XIAO ESP32-S3 Sense** with an **OV5640** camera module.
- **Origin:** the variant up to `1.1.2-xiao-ov5640.44` is the work of **Sam Lovick**
  ([SamLovick/Prusa-Firmware-ESP32-Cam](https://github.com/SamLovick/Prusa-Firmware-ESP32-Cam), branch
  `xiao-esp32s3-ov5640`). This fork continues it from `.45` on. Later changes of that branch are taken over one by one,
  the entries below name them.

The variant string is shown at boot on the serial console and on the web
interface (System section, "Variant" row).

Version format: `1.1.4-xiao-ov5640.N`, where `1.1.4` is the upstream base and
`N` is the local revision.

---

## 1.1.4-xiao-ov5640.64 — 2026-12-26

### Changed
- **More compact web interface**: the settings in the tabs Camera and System are in groups, side by side when the window is
  wide enough. The tabs start at the left edge.
- The icons (theme, light, refresh, reboot) are in the header, they no longer wrap below the tabs.

## 1.1.4-xiao-ov5640.63 — 2026-12-26

### Changed
- **"Format SD card"** (tab System) replaces "Recover / Reformat SD": it formats every card to FAT32, not only a card that can
  not be read. ALL files on the card are lost. It is refused during a timelapse recording. The formatting runs in the
  background, the web page stays usable. `/sd_format` needs `confirm=erase`.

## 1.1.4-xiao-ov5640.62 — 2026-12-26

### Fixed
- **Deleting files during a recording** ("Delete ALL", "Delete selected") also deleted the running recording. The next frame
  then failed with a write error (errno 5) and the file system of the card could be damaged. The running recording is now kept.

### Changed
- **Files on the microSD card and the logs are shown in the web interface**, in the tabs Timelapse and System, not on empty
  pages. The files are sorted (videos first, the newest at the top), with readable sizes and the total size.
- "Download snapshot" saves the photo as a file with date and time. The capacity of the card is shown in GB.

## 1.1.4-xiao-ov5640.61 — 2026-12-26

### Added
- **The oldest timelapse videos are deleted when the microSD card is almost full**: below 512 MB of free space until 1 GB is
  free (small cards: 1/16 and 1/8 of the card, `TIMELAPS_CLEAN_*`). The newest video, the current recording, photos and other
  files are kept, each deleted video is in the log. **On by default**, also after the update; switch in the tab Timelapse.

## 1.1.4-xiao-ov5640.60 — 2026-12-26

### Changed
- **New favicon** of the web interface: a camera that ends in a print nozzle. A browser may show the old icon until its
  cache expires.

## 1.1.4-xiao-ov5640.59 — 2026-12-25

### Fixed
- **Preview image of the print** did not arrive: the download from the printer stalled after 2 to 5 KB. The printer waits
  for the acknowledgement of each packet, the camera now sends it at once instead of up to 250 ms later.
- The path of the image is percent-encoded (umlauts, `%`, `#`, brackets). A failed download or an answer 404 is repeated
  with the next polls, up to 20 attempts. `/pl_thumb` and the log show why there is no image.

## 1.1.4-xiao-ov5640.58 — 2026-12-24

Based on changes by **Sam Lovick** (`1.1.2-xiao-ov5640.46` and `.50` with its follow-up of
[SamLovick/Prusa-Firmware-ESP32-Cam](https://github.com/SamLovick/Prusa-Firmware-ESP32-Cam)), adapted to this fork.

### Added
- **Autofocus at the start of the print** (PrusaLink, OV5640 with autofocus): 30 s after the nozzle reached the printing
  temperature. Switch: `ENABLE_AUTOFOCUS_ON_PRINT`.

### Changed
- **"Record every print" starts when the printing really starts**, 50 s after the nozzle reached the printing temperature, and
  not with homing, levelling and heating. The signal is the first nozzle target above the levelling temperature. Without
  such a step a nozzle that is hot for 5 more minutes is enough; the recording starts at the latest 30 minutes after the
  start of the job. A job that continues after an interruption is recorded again at once. `PRUSALINK_TIMELAPSE_WAIT false`
  gives the old behaviour, the times are `PRINT_START_*`.
- **Local time instead of UTC** in the file names of photos and videos, EXIF and log, with automatic daylight saving:
  `NTP_TIMEZONE` (POSIX time zone, default Central Europe, `UTC0` = as before) replaces `NTP_GTM_OFFSET_SEC` and
  `NTP_DAYLIGHT_OFFSET_SEC`. Prusa Connect gets the matching offset. Existing files keep their names.

## 1.1.4-xiao-ov5640.57 — 2026-12-24

Based on changes by **Sam Lovick** (`1.1.2-xiao-ov5640.46`, `.47` and `.50` of
[SamLovick/Prusa-Firmware-ESP32-Cam](https://github.com/SamLovick/Prusa-Firmware-ESP32-Cam)), adapted to this fork.

### Fixed
- **Photos with many details were lost:** the camera driver reserves width x height / 5 bytes for a photo (384,000 bytes at
  1600x1200) and drops bigger ones. The buffer now has 0.5 bytes per pixel, at most 983,040 bytes (`CAMERA_JPEG_BUFFER_MAX`),
  when there is enough free PSRAM.
- **Slow uploads** to Prusa Connect were cancelled after 20 s. An upload now continues for up to 60 s as long as the data move
  (`PHOTO_SEND_TIMEOUT`); it ends when one write has no progress for 5 s (`HOST_SOCKET_TIMEOUT`). The status is
  "PHOTO SENDING TIMEOUT!" or "PHOTO SENDING STALLED!".
- **"Autofocus command failed" although it worked:** the sensor confirms the command only after the focusing, which can take
  longer than the 500 ms the firmware waits.

### Changed
- The camera waits up to 20 s (was 10 s) for the response of Prusa Connect; a response slower than 5 s is written to the log.

## 1.1.4-xiao-ov5640.56 — 2026-12-23

### Added
- **Printer values under the photo** (PrusaLink): file name and preview image of the print, progress, remaining time and
  time of the end, nozzle and bed temperature, Z, speed, flow, fans. `/status` has them as `pl`, the image is
  `/pl_thumb`. The image is read once for each print and kept in the PSRAM.

### Fixed
- **Timelapse video:** a card that no longer takes data is noticed at the start of the recording, not with the first
  frame, and no empty `.avi` stays on the card. The tab Timelapse shows the reason (no free space, cannot create the
  file, cannot write to the card) until the next successful start. `/status` has it as `tl_err`, the log also has
  the file, the number of frames and errno.

## 1.1.4-xiao-ov5640.55 — 2026-12-18

Tested on the XIAO ESP32-S3 Sense with OV5640 (ESP-IDF build): WiFi and mobile data, photos, web server.

### Security
- **libpeer:** STUN parser checks the header and attribute lengths against the received packet. A crafted UDP packet
  overflowed the stack before the integrity check (found with a host fuzz test, AddressSanitizer). ICE candidate
  parser with field widths, long SDP lines and `ice-ufrag`/`ice-pwd` cut instead of overflowing.
- **Web server:** requests of another web site (`Sec-Fetch-Site: cross-site` or a foreign `Origin`) are answered with
  403. A foreign page in the browser of a LAN user could change settings or upload a firmware (CSRF). Stream and photo
  stay embeddable; curl, scripts and Home Assistant are not affected.
- `/json_input` shows only the first 2 characters of the Prusa Connect token; saving the masked value keeps the token.
  `/set_hostname` accepts letters, digits, `.` and `-` only; a too long token is rejected.

### Added
- IPv6 for WebRTC: the camera gets a global IPv6 address and offers an IPv6 host candidate. IPv6 self test after the
  start (STUN over IPv6 from the candidate address, result in the log and in `/status` `webrtc.ipv6_test`).
- TURN client in libpeer (UDP, RFC 8656; host tested against a TURN server). Off: Prusa gives the camera and the app
  the same TURN credentials and answers the camera with 486 (allocation quota reached), also when the app has no relay
  (`WEBRTC_TURN_ENABLE`, `WEBRTC_TURN_FALLBACK`).
- Log: details of each WebRTC request (transport policy, plan priority, TTL, form of the TURN credentials without
  the secret); ICE diagnostics every 5 s (pairs, checks, all received packets per IP version, dropped and rejected
  checks).
- Crash dump summary in the log after a crash (task, PC, backtrace, ELF id), resolved with addr2line and the ELF of
  the build; afterwards the dump is erased.

### Changed
- Socket.IO task stack 8192 B (was 6400 B).
- A photo is skipped at most 5 s after a live video request (`LIVE_VIDEO_PENDING_TIMEOUT`), only when the camera is
  not live yet.

### Fixed
- Photos stopped ("Photo skipped: the live video starts") when a live video request arrived while the camera was
  already live.

### Known limits
- Over mobile data the video needs a TURN relay of the Prusa app. Prusa seems to allow one relay per account at a
  time: shortly after a stream the first request gets none, a later one (about 20–40 s) connects. Without relay no
  packet of the phone reaches the camera, also not over IPv6 (the IPv6 path of the camera works).

## 1.1.4-xiao-ov5640.54 — 2026-12-18

Tested on the XIAO ESP32-S3 Sense with OV5640: live video in the Prusa app over WiFi and over mobile data.

### Added
- **Live video in Prusa Connect and the Prusa app** (WebRTC, H.264), only in the new ESP-IDF build (`idf/`, see
  `idf/README.md`). The camera reports the feature `WebRtc`, answers the WebRTC request with its offer and sends
  320×240 with 12 fps (software encoder esp_h264, about 50 ms per frame, 100–150 kbit/s; libpeer). One viewer at a time.
- Over mobile data the connection runs over the TURN relay of the app. The camera checks all candidate pairs in
  parallel (one check every 20 ms) and answers a check of the app on its path at once. If the app sends no relay
  candidate with its first request, its second request (after about 20 s) connects.
- During the live video the sensor runs in YUV 320×240. The photo for Prusa Connect, the MJPEG stream and the photos
  on the SD card are 320×240 in this time (software JPEG); the timelapse video skips them. Afterwards the camera returns
  to the configured resolution and takes a new photo. The switch takes about 1 s each way and starts with the request.
- `/status`: state of the live video under `webrtc` (state, fps, kbit/s, encoder time, free internal RAM).
- ESP-IDF build: a new firmware is marked as valid only after 60 s with WiFi; before, a restart returns to the previous
  firmware.

### Changed
- OV5640 autofocus firmware: loaded with I2C burst writes, 0.13 s instead of about 4.5 s (also at boot).
- A photo in progress skips its exposure settling when a live video request arrives.
- `SOCKETIO_ENCODE_BUFFER_SIZE` 4096 (the offer is about 1 KB).
- The arduino-cli build is unchanged (without WebRTC).

### Fixed (libpeer, `idf/components/libpeer`)
- Video packets are no longer lost when the WiFi TX queue is full (wait 1 ms and send again).
- STUN checks use random transaction ids; `addr_equal()` compares the addresses (it was a stub).

## 1.1.4-xiao-ov5640.53 — 2026-12-18

Compiled. Not tested on hardware yet.

### Changed
- Up to three clients can open the stream at the same time
  (`STREAM_MAX_CLIENTS` in `mcu_cfg.h`). The camera captures each frame once,
  the clients share it; a slow client skips frames. The frame rate shown is the
  rate of the camera.
- `/stream.mjpg?id=N` and `/stream_stop?id=N` end only the own stream, without
  `id` all streams end. `/status` reports `streams` and `streams_max`.

## 1.1.4-xiao-ov5640.52 — 2026-12-16

Compiled, web interface tested with a simulated camera. Not tested on hardware yet.

### Changed
- Based on the Prusa release 1.1.4: Socket.IO connection to Prusa Connect and the
  Prusa app, Arduino core 4.0.0, source files in `src/`.
- Web interface: the look of Prusa 1.1.4 with light and dark theme, extended with
  the tabs **Focus & zoom** and **Timelapse**. All functions of .51 are kept.
- The trigger interval can be 1 - 600 s.
- The resolution of the stream is stored in EEPROM. The saved value of older
  variants is moved there at the first start, all other settings stay as they are.

### Added
- Question before the reboot of the camera.
- 2048x1536 and 2560x1920 are known to the Socket.IO connection.

## 1.1.3-xiao-ov5640.51 — 2026-12-16

### Changed
- Web interface without jQuery, all web files are stored and sent compressed
  (30 KB instead of 178 KB).
- The readable web files are in the folder `webpage`. After a change run
  `python3 webpage/webpage_h_generator.py`, it writes `WebPage_Data.h`.
- Wi-Fi sleeps between the beacons of the router when the web page was not used
  for 30 s, for less heat. Full power during the live view and firmware updates.
  Switch off with `WIFI_POWER_SAVE` in `mcu_cfg.h`.

### Added
- Links to Prusa Connect, Printables and the PrusaLink page of the own printer. The
  printer link uses the IP address from the Timelapse tab and appears when the API
  key is saved.
- System tab: free RAM (also the lowest value since the start) and free PSRAM.

### Removed
- `/action_sderase`: it only set a flag that nothing read.
- `/web_ota_update` and `/check_web_ota_update`, when the cloud update is disabled.
  `/web_ota_update` stopped the photo upload until the next restart.

## 1.1.3-xiao-ov5640.50 — 2026-12-16

### Added
- Camera tab: own resolution for the live view, up to the resolution of the photo.
  A smaller one runs smoother. The frame rate is shown under the live view.

### Changed
- Photos for Prusa Connect, the timelapse video and the SD card are taken in the
  full photo resolution during the live view too. With another live resolution the
  live view pauses for about a second for each photo.
- Web interface more compact: photo, buttons and most tabs fit common PC screens
  without scrolling, also with the bookmarks bar of the browser.

## 1.1.3-xiao-ov5640.49 — 2026-12-16

### Added — watch the timelapse during the recording
- Timelapse tab: "Show recording so far" plays the frames recorded until now in
  place of the photo, with pause and a slider. The recording continues. After its
  end the last recording can be shown until the next one starts or the camera
  restarts.
- Long recordings are played with at most 200 frames; the slider reaches every frame.
- `/tl_frame?n=N`: one JPEG frame of the running or last recording.

## 1.1.3-xiao-ov5640.48 — 2026-12-16

### Changed — web interface
- The photo stays visible on the left, all settings are in tabs on the right. On
  phones the page fits the screen (the viewport tag was wrong before).
- A new photo appears by itself, with the time when it was taken. Changing an
  image setting, the zoom or the focus takes a new photo right away.
- The live view runs in place of the photo instead of a new window. One live view
  at a time; a second window says so.
- Timelapse, PrusaLink and the SD card files are in their own tab. Autofocus
  buttons are hidden for cameras without autofocus. Reboot asks first.
- Network names from the Wi-Fi scan are no longer inserted as HTML.

### Added
- `/status`: small JSON with the state of photo, stream, printer and timelapse.
- `/stream_stop`: ends the live view.

### Fixed
- The timelapse video also gets frames while the live view runs.
- Changing the resolution during the live view could read released memory.
- Photos are sent and saved from their own copy, so starting the live view during
  an upload no longer damages the photo.
- `/stream.mjpg` now requires the login when web authentication is on.

## 1.1.3-xiao-ov5640.47 — 2026-12-16

### Changed — upstream base 1.1.2 -> 1.1.3
- Merged the Prusa release v1.1.3: logging in its own task, camera re-init and
  photo capture in one task, microSD hotplug, WiFi Enterprise (PEAP), one
  timelapse folder per day, cached web pages, two more supported boards.
- Libraries: AsyncTCP 3.5.0, ESPAsyncWebServer 3.12.1, ArduinoJson 7.4.3,
  DHTNEW 0.5.5.
- All variant features are kept. The SD page on the System tab now also lists and
  deletes the files in the per-day timelapse folders.

### Changed — resolution numbering follows upstream
- 7 = 1280x720, 8 = 1920x1080 (as upstream), 9 = 2048x1536, 10 = 2560x1920.
  Up to .46 the values were 7 = 1920x1080, 8 = 2048x1536, 9 = 2560x1920.
- **After updating from .46 or older, check the resolution on the Config page once.**
  A saved 1920x1080, 2048x1536 or 2560x1920 comes up one step smaller. Other
  settings are kept.

## 1.1.2-xiao-ov5640.46 — 2026-12-16

### Changed — WiFi setup through the service AP instead of built-in credentials
- `WIFI_FORCE_STA_CREDENTIALS` is now false and `FACTORY_CFG_ENABLE_SERVICE_AP`
  is 1. A new or erased board opens the AP `ESP32_camera` (password `12345678`);
  set the WiFi at http://192.168.0.1. Binaries no longer contain credentials.
- WiFi changes made in the web UI now survive a reboot (the forced credentials
  used to overwrite them).
- Updating a configured camera keeps its saved WiFi and its saved "service AP
  off" setting. The AP can be switched on in the web UI.

## 1.1.2-xiao-ov5640.45 — 2026-12-16

### Added — one firmware for OV2640, OV3660 and OV5640
- The sensor is detected at boot and everything that assumed an OV5640 now
  follows it. No build option is needed to change camera modules.
- Autofocus firmware is uploaded to an OV5640 only. Before, it was written to any
  sensor, followed by a 5 s wait and "[AF] Firmware load timeout".
- Brightness/contrast/saturation: the direct register writes (0x558x) are used on
  OV5640 and OV3660, which share that layout. On the OV2640 they hit unrelated
  registers, so it now gets the driver's own -2..2 steps.
- "Lock exposure to current" reads the OV2640's own exposure/gain registers.
- Resolution is limited to what the sensor supports (OV2640 1600x1200, OV3660
  2048x1536) and the web UI offers only those. The saved value is kept, so
  refitting an OV5640 restores its resolution.
- EXIF camera model is the detected sensor instead of always "OV5640".

### Fixed — staircase log output on serial terminals
- Log lines on the serial console now end in CR+LF. SD card log unchanged.

## 1.1.2-xiao-ov5640.44 — 2026-12-13

### Fixed — timelapse AVI had no index (VLC asked to build one before seeking)
- The recorder (`avi.cpp`) wrote a correct RIFF/AVI header but no `idx1`
  chunk. Players could play the file but could not seek it, and VLC showed
  its "broken or missing index" prompt (seen on `tl_2026-12-13_00-23-09.avi`,
  235 frames).
- The size of every frame is now kept in a small PSRAM table (4 bytes a frame,
  grown 4 KB at a time; a 24 h print at one frame every 10 s needs ~35 KB).
  When the recording stops, a standard `idx1` is appended (offsets from the
  `movi` code, every frame a key frame), then the header gets
  `AVIF_HASINDEX`, the final RIFF size and `dwSuggestedBufferSize`.
- The header is still rewritten after every frame, so a recording cut short by
  a power loss still plays (without an index, as before). The index is written
  and flushed before the RIFF size is grown, so a power loss during the index
  write leaves that same playable file.
- If the table cannot grow (no memory), the log says so and the file simply
  ends without `idx1`, as before.
- Tested off-device by running the same `avi.cpp` with the 235 frames of that recording: frame
  data byte-identical to the old writer, `idx1` entries all match the chunks,
  odd-length frames padded correctly, 2500-frame and no-memory runs OK. VLC
  reports "HAS_INDEX ... created 235 index entries" and no index warning.

### Fixed — timelapse AVI (and live stream) upside down with "Image rotation 180°"
- "Image rotation" only set the EXIF orientation tag in photos. Prusa Connect
  and browsers honour that tag, so photos looked right, but the AVI frames
  (raw sensor JPEGs - AVI players ignore EXIF) and the live stream
  (`CAMERA_EXIF_ROTATION_STREAM` is false) came out upside down. The camera in
  the top corner of the Core One is set to 180°.
- 180° is now done in the sensor: mirror and flip are both toggled (XOR with the
  "Horizontal mirror" / "Vertical flip" switches, which still work on
  top). Photos then get EXIF orientation 1, so nothing is turned twice. Photos,
  Prusa Connect, the live stream and the AVI timelapse are all the right way up
  from the same saved setting; changing the setting applies at once.
- New `CAMERA_ROTATE_180_IN_SENSOR` in `mcu_cfg.h` (true). Set it to false to go
  back to EXIF-only 180°.
- 90° and 270° can't be done by the sensor, so they stay EXIF-only: photos are
  turned, the stream and AVI are not.
- Photos already on the SD card keep their old EXIF tag and still display
  correctly. Pan/tilt for digital zoom follows the new mapping (no EXIF
  rotation, so no pan compensation is needed for 180°).

## 1.1.2-xiao-ov5640.43 — 2026-12-05

### Fixed — photo upload failed when its size was an exact multiple of 2048 bytes
- Ported from upstream 1.1.3 (prusa3d/Prusa-Firmware-ESP32-Cam, 9 Nov 2026).
  `SendDataToBackend()` sends a photo in `PHOTO_FRAGMENT_SIZE` (2048-byte)
  pieces. The full-fragment test used `<`, so when the photo size was an exact
  multiple of 2048 the last fragment was never sent (and the remainder branch
  sends nothing for a zero remainder). The server got a short body and the log
  showed "ERROR SEND DATA TO SERVER! INCORRECT DATA LENGTH!". Now `<=`.
- Affects about 1 photo in 2048; the next photo was unaffected.
- The rest of upstream 1.1.3 is not merged here.

## 1.1.2-xiao-ov5640.42 — 2026-10-30

### Fixed — default printer IP must point at the PRINTER
- `PRUSALINK_DEFAULT_IP` is the printer's LAN IP, not the camera's - make sure
  it points at your Prusa printer, or just set the Printer IP in the web UI.
- A DNS hostname would be cleaner but the EEPROM IP field holds max 15 chars, so
  use an IPv4 address. Only affects the EEPROM-empty / factory-reset case.

## 1.1.2-xiao-ov5640.41 — 2026-08-15

### Changed — default printer IP
- `PRUSALINK_DEFAULT_IP` is a configurable default: set it to your printer's LAN
  IP in `mcu_cfg.h`, or leave it and enter the IP in the web UI.

## 1.1.2-xiao-ov5640.40 — 2026-08-15

### Changed — "Update from File" button disabled until a valid .bin is chosen
- The firmware-update button now starts disabled and only enables once a file
  ending in `.bin` is selected (`fwFileChanged()` on the file input's onchange).
  `uploadFile()` also guards up front, so it can no longer be run with no file
  (which previously threw on `file.size`).

## 1.1.2-xiao-ov5640.39 — 2026-08-15

### Fixed — SD files page still blank (v38 fix was insufficient)
- `AsyncResponseStream` still accumulates the whole body in RAM before sending,
  so a large/failed build produced a blank page (no buttons) just like before.
- Split the page: `/sd_files` is now a tiny STATIC shell that always renders
  (buttons incl. Delete ALL visible immediately), and the file list loads
  separately from a new capped `/sd_list` endpoint (plain text, max 500 entries,
  builds a bounded ~20 KB String). Even if the SD scan is slow or fails, the
  buttons are usable - so Delete ALL can clear a backlog that won't list.

## 1.1.2-xiao-ov5640.38 — 2026-08-15

### Fixed — SD files page hung with a large backlog
- `/sd_files` built the whole listing into one String; a folder with thousands
  of old stills exhausted the internal heap and the page never loaded. Now it
  streams the response (`beginResponseStream`) and caps the list at 1000 rows.

### Added — "Delete ALL" for the timelapse folder
- New button + `/sd_delete_all` route (POST + confirm) to clear the whole
  /timelapse backlog. Deletes in bounded batches of 200 per request and the page
  calls it repeatedly until "done", so a huge backlog can't block the server.

## 1.1.2-xiao-ov5640.37 — 2026-08-15

### Added — digital pan/tilt for the zoom (virtual PTZ)
- When zoomed in, the software crop window can now be panned/tilted within the
  frame instead of always being centred. `panPos`/`tiltPos` (0..100, 50 =
  centred) offset the crop in `ApplySoftwareZoom()`; no extra processing cost.
  At 1.0x there is no travel so it stays centred.
- `Camera::SetPan/SetTilt/GetPan/GetTilt`, route `/pantilt?pan=&tilt=`.
- Main page shows a draggable green box inside a frame rectangle: the box size
  tracks the zoom level, and dragging it pans/tilts the view (mouse + touch).
  Inert at 1.0x.
- Rotation-aware: pan/tilt are in DISPLAY space, mapped back through the EXIF
  image rotation (0/90/180/270) in `ApplySoftwareZoom()` so a rotated image pans
  the correct way (e.g. at 180deg the axes are flipped). H-mirror/V-flip need no
  compensation (baked into the frame the crop uses).

### Added — zoom/pan/tilt persist across reboots and in the preset
- Zoom, pan and tilt are now persisted to NVS (namespace "camptz") and restored
  at boot (`LoadPtzFromNvs()` in `LoadCameraCfgFromEeprom`, zoom re-clamped to the
  framesize max). Zoom persists on change; pan/tilt persist on drag-release only
  (`/pantilt?...&save=1`) to avoid flash wear during a drag. Preferences skips
  unchanged writes.
- Zoom/pan/tilt are also included in the Save/Load camera-settings preset, so a
  saved baseline restores the framing too. The page loads the persisted pan/tilt
  on open so the box shows the real position.

## 1.1.2-xiao-ov5640.36 — 2026-08-15

### Added — save/restore camera settings preset
- "Save current" / "Load last saved" buttons by the exposure controls, so after
  locking exposure and tuning brightness/contrast/saturation you can bank the
  setup and roll back to it. Stored in NVS flash (`Preferences`, namespace
  "campreset"), separate from the EEPROM config.
- `Camera::SaveSettingsPreset()` / `LoadSettingsPreset()` / `HasSettingsPreset()`;
  routes `/cam_save` and `/cam_load`. Preset covers brightness, contrast,
  saturation, h-mirror, v-flip, exposure ctrl, AWB + AWB gain + WB mode, BPC,
  WPC, raw gamma, AEC2, AE level, AEC value, gain ctrl, AGC gain. Load also
  writes them to the normal config so the restored preset survives a reboot.
- Note: brightness/contrast/saturation already tune correctly on top of a locked
  exposure (adjusting them re-applies without releasing the lock).

### Added — fine brightness/contrast/saturation (direct ISP registers)
- The driver only exposes -2..2 for these (very coarse). Now the sliders write
  the OV5640 ISP magnitude registers directly for fine control - hardware, so no
  per-frame CPU cost: brightness 0x5587/0x5588, contrast 0x5585/0x5586,
  saturation 0x5583/0x5584. A coarse driver call is still made first to keep the
  SDE block enabled, then the fine value overwrites it in `ApplyCameraCfg()`.
- Slider ranges widened: brightness/saturation -64..64 (step 2), contrast
  -24..24 (step 1); neutral = 0. Old -2..2 stored values now read as near-neutral,
  so re-tune once. Values still fit the existing int8 config/preset storage.

## 1.1.2-xiao-ov5640.35 — 2026-08-15

### Fixed — web UI extremely slow (full-FAT scan on every SD log write)
- `isCardCorrupted()` ran `SD_MMC.usedBytes()` (a full FAT walk) on every SD log
  append. With verbose logging on, every web request writes to the SD log, so
  the async web server stalled on repeated FAT scans (seconds each on a real
  card, worse at 10 MHz) while Prusa Connect's capture task stayed fast.
- Replaced with a cheap `cardType()` presence check (no bus scan). Free space is
  still tracked by `CheckCardUsedStatus()`; a full card / write error is still
  caught by `file.getWriteError()` in `AppendFile()`.
- Tip: keep the log level at Info for normal use - Verbose writes every web
  request to the SD card (both slow and extra card wear).

## 1.1.2-xiao-ov5640.34 — 2026-08-15

### Changed — SD clock lowered to 10 MHz (write reliability)
- `SD_INIT_FREQ_KHZ` 20000 -> 10000. The XIAO Sense runs the SD in 1-bit mode
  over the camera FPC connector, where 20 MHz is marginal and can corrupt
  writes. 10 MHz is slower but plenty for timelapse-sized writes and should
  improve reliability. The 400 kHz mount fallback is unchanged. (Card quality
  and power supply remain the other two suspects for repeated corruption.)

## 1.1.2-xiao-ov5640.33 — 2026-08-15

### Added — SD file manager: multi-select download & delete
- The SD files page (`/sd_files`) now has a checkbox per file plus a header
  "select all", and "Download selected" / "Delete selected" buttons.
- Download selected triggers a sequential download of each ticked file.
- Delete selected posts to the new `/sd_delete` route (POST + `confirm=yes`,
  auth-protected), which deletes the ticked files from the timelapse folder
  (basename-only, rejects path separators / `..`). Page reloads after.
- Main-page button relabelled "SD card photos" -> "SD card files" (it lists
  both photos and `.avi` videos, which share the /timelapse folder).

## 1.1.2-xiao-ov5640.32 — 2026-08-15

### Added — "Lock exposure to current" (stops AEC hunting)
- On a fixed scene the OV5640's auto-exposure/auto-gain hunt, so the picture
  swings between washed-out-bright and dark-high-contrast. New one-click lock
  reads the exposure the AEC has currently settled on (registers 0x3500..0x3502)
  and the current gain, pins them, and turns OFF auto-exposure and auto-gain so
  nothing keeps re-metering - it freezes at a *good* exposure with no jump.
- `Camera::LockExposureToCurrent()`, `/lock_exposure` route, and a "Lock exposure
  to current" button beside the exposure controls on the config page. White
  balance is left on auto (it wasn't the cause). Re-enable the "Automatic
  Exposure/Gain Control" switches to resume auto metering.

## 1.1.2-xiao-ov5640.31 — 2026-08-15

### Added — SD card corruption recovery (no Windows needed)
- FAT on a cheap card can be left corrupt if power is cut mid-write, after which
  the card is unreadable until reformatted. The device now detects this and lets
  you recover it from the browser instead of pulling the card and using Windows.
- `MicroSd::FormatCard()` reformats the card to FAT32 by mounting with
  `format_if_mount_failed` (a card that already mounts cleanly is left untouched,
  so this can't wipe a healthy card). New `/sd_format` route (POST + `confirm=yes`,
  auth-protected) and a "Recover / Reformat SD" button on the System page.
- Boot now distinguishes "card present but filesystem corrupt" (recoverable)
  from "no card / not responding", logs it clearly, and the System page card
  status shows "Corrupt - use Recover/Reformat below" via `GetCardMountFailed()`.
- Note: write durability was already sound (AVI flushes per frame, photos
  open/write/close, log file flushes per line); this adds recovery, which is the
  practical fix for power-loss FAT damage.

## 1.1.2-xiao-ov5640.30 — 2026-08-15

### Added — zoom limited by framesize (safety)
- Max digital zoom is now capped per framesize so the centre crop never falls
  below `ZOOM_MIN_OUTPUT_WIDTH` x `ZOOM_MIN_OUTPUT_HEIGHT` (640x480). Bigger
  framesize -> more zoom (2592->4x, 1600->2.5x, 1920x1080->2.25x, 800->1.25x,
  640 and below -> no zoom). New `Camera::GetMaxZoom()`; `SetZoom()` clamps to
  it and `SetFrameSize()` re-clamps the stored zoom.
- `/zoom` now returns `current,max` (percent). The web slider sets its `max`
  from this and shows the ceiling (e.g. "2.0x (max 2.5x)"), so you can't drag
  the zoom past the point where the crop would be too small.

## 1.1.2-xiao-ov5640.29 — 2026-08-15

### Fixed — software zoom too dark
- The RGB565 re-encode gave correct hue but a very dark image (the library's
  RGB565 path under-scales the 5/6-bit channels). Switched the re-encode to
  RGB888: expand each decoded RGB565 channel to full 8-bit with bit replication
  (0x1F -> 0xFF) and encode as RGB888 (B,G,R order, the esp32-camera memory
  layout). Correct brightness and colour, no library RGB565 ambiguity.

## 1.1.2-xiao-ov5640.28 — 2026-08-15

### Fixed — software zoom colours scrambled (psychedelic false colour)
- `jpg2rgb565` writes native little-endian RGB565, but `fmt2jpg` defaults to
  big-endian (camera-hardware order), so re-encoding scrambled the R/G/B bits.
  Wrap the re-encode in `jpgSetRgb565BE(false)` / `jpgSetRgb565BE(true)` so the
  encoder reads the decoded buffer in the correct byte order.

## 1.1.2-xiao-ov5640.27 — 2026-08-15

### Changed — digital zoom is now done in software
- Replaced the OV5640 ISP-windowing zoom (`set_res_raw`) with a pixel-domain
  centre crop. The sensor always outputs its full framesize (normal, correct
  white balance), and `ApplySoftwareZoom()` decodes each captured JPEG, copies
  out the centred `100/zoom` crop and re-encodes it. This eliminates the magenta
  colour cast completely — the crop uses the sensor's normal full-frame colour.
- Trade-off: a zoomed frame is a lower-resolution 1:1 centre crop (no upscaling),
  so the JPEG dimensions shrink with zoom. For large framesizes the decode is
  done at a reduced JPEG scale so the RGB buffer fits in PSRAM.
- Applied to both the still-photo path and the live stream. Re-encoded frame is
  written back within the original buffer length (quality is reduced if needed),
  so the driver frame buffer is never overrun.

## 1.1.2-xiao-ov5640.26 — 2026-08-15

### Reverted — zoom binning
- `.25`'s `binning=true` produced a garbled dark image, so reverted to
  `binning=false` (zoom works but with the magenta cast). Quick fixes for the
  cast are exhausted (AWB re-apply, ISP reorder, binning); a clean fix needs
  replicating the OV5640 driver's per-mode `set_res_raw` register math for a
  cropped window - deferred pending a decision on whether it's worth it.

## 1.1.2-xiao-ov5640.25 — 2026-08-15

### Changed — zoom colour (attempt 3: binning)
- The reorder in `.24` didn't clear the magenta cast, so it's the scaler, not
  white balance. Switched the zoom `set_res_raw` to `binning=true` (2x2, as the
  driver uses for downscaled modes) - reading the window without binning
  mishandles the Bayer green pixels and gives the magenta tint. The zoom window
  is now clamped to >= 2x the output so the binned readout still covers it
  (slightly reduces max zoom at a given resolution). Testing.

## 1.1.2-xiao-ov5640.24 — 2026-08-15

### Fixed — zoom colour cast (attempt 2)
- The `.22` fix (re-applying AWB after `set_res_raw`) wasn't enough - the
  windowing resets more ISP state than just white balance. Reordered so the
  zoom window is set FIRST (`ApplyZoomWindow()` at the start of
  `ApplyCameraCfg()`), then the full sensor/ISP config is applied on top. Zoom
  now re-runs the whole `ApplyCameraCfg()`. If a cast still remains it's the
  OV5640 ISP scaler itself (fixed offset/total values), which is the next thing
  to tune.

## 1.1.2-xiao-ov5640.23 — 2026-08-14

### Changed — local-file OTA only (GitHub UI removed)
- The **Update from File** OTA (upload a compiled `.bin` via the web) was always
  functional and independent of the disabled GitHub cloud update. Cleaned up the
  System page: removed the GitHub-only controls ("Available from cloud",
  "Check for Updates", "Update from Cloud"), leaving the file picker +
  **Update from File**, with a hint to pick `ESP32_PrusaConnectCam.ino.bin`
  (Arduino: Sketch -> Export Compiled Binary). GitHub cloud update stays off
  (`ENABLE_OTA_CLOUD_UPDATE false`). After a file update the UI says "Please
  reboot MCU" - reboot to run the new firmware.

## 1.1.2-xiao-ov5640.22 — 2026-08-14

### Fixed — zoom colour cast
- Digital zoom gave a magenta/purple tinge: changing the OV5640 readout window
  (`set_res_raw`) disturbs the ISP auto white balance and the gains don't
  re-converge. `Camera::ApplyZoom()` now re-applies the colour/AWB config
  (whitebal, awb_gain, wb_mode, brightness, contrast, saturation, dcw) after
  the window change, so AWB restarts and the cast clears.

### Fixed — stale web pages after firmware update
- HTML pages are now served `no-cache` (they change with the firmware), instead
  of the 24h `max-age` that made updated pages/buttons not appear until the
  browser cache expired or a manual hard-refresh. Static assets (JS/CSS/icons)
  keep the long cache. (One last cache-clear/hard-refresh is needed to pick up
  this build; after that, updates show immediately.)

## 1.1.2-xiao-ov5640.21 — 2026-08-14

### Added — digital zoom (OV5640) - FIRST CUT
- Digital zoom slider (1.0x-4.0x) on the main page. Uses the OV5640 ISP
  windowing (`sensor->set_res_raw`) to read a centered sub-window of the array
  and scale it to the output resolution - done in the sensor, full frame rate,
  no crop/re-encode. `Camera::SetZoom()`/`ApplyZoom()`; web route
  `/zoom?level=100..400`. Re-applied automatically after resolution changes.
- **First cut / needs on-hardware tuning:** the 4:3 base window + timing values
  are the OV5640 driver's, and to avoid ISP upscaling the crop window is
  clamped to >= the output size, so **higher zoom requires a lower resolution**
  (e.g. big zoom works at VGA, little/none at UXGA). If the image comes out
  shifted or distorted, the window/offset/total numbers in `Camera::ApplyZoom()`
  are what we tune. Best on 4:3 resolutions (FHD 16:9 may distort).

## 1.1.2-xiao-ov5640.20 — 2026-08-14

### Added — PrusaLink printer IP + API key in the web UI (EEPROM-backed)
- **Printer IP** and **API key** fields on the main page (`/pl_config` get/set).
  Stored in EEPROM (2 new fields) so the device polls autonomously without a
  browser. IP defaults to `PRUSALINK_DEFAULT_IP`; key has no
  default and is **masked** in the UI (password field; only overwritten when a
  new value is typed). Removed the compile-time IP/key defines.
- Status shows `no api key` until a key is entered.

## 1.1.2-xiao-ov5640.19 — 2026-08-14

### Added
- **"Auto timelapse on print" toggle** on the main web page (switch under the
  printer status). Runtime enable/disable of the PrusaLink auto start/stop,
  no recompile needed. Default from `PRUSALINK_AUTO_TIMELAPSE`. Web route
  `/pl_auto?on|off`; state shown in `/prusalink_status` (`[auto-TL ON/OFF]`).
  Disabling mid-print still finalizes an already auto-started recording.

## 1.1.2-xiao-ov5640.18 — 2026-08-14

### Added — PrusaLink print-state polling + auto timelapse
- New `prusalink.cpp`/`prusalink.h`: polls the printer's local PrusaLink v1 API
  (`GET /api/v1/status` with `X-Api-Key`) every `PRUSALINK_POLL_INTERVAL_S` and
  interprets `printer.state`. Targets Prusa Core One / Buddy-firmware printers.
- When the printer starts a print (`PRINTING`/`PAUSED`), the MJPEG-AVI timelapse
  **auto-starts**; when the print ends it **auto-stops/finalizes** the file.
  Only auto-stops recordings it auto-started (manual recordings are left alone).
- Printer state is shown on the main web page ("Printer (PrusaLink)") and via
  `/prusalink_status`.
- Config in `mcu_cfg.h`: `ENABLE_PRUSALINK`, `PRUSALINK_PRINTER_IP`,
  `PRUSALINK_API_KEY`, `PRUSALINK_POLL_INTERVAL_S`, `PRUSALINK_AUTO_TIMELAPSE`.
  **Set the printer IP + API key** (printer: Settings -> Network -> PrusaLink).
- Poll runs in `System_Main()` (rate-limited); plain HTTP, no TLS.

## 1.1.2-xiao-ov5640.17 — 2026-08-14

### Added — on-device MJPEG-AVI timelapse video
- New `avi.cpp`/`avi.h` `AviRecorder`: wraps the camera's JPEG frames into a
  standard MJPEG-AVI on the SD card (plays in VLC/most players). The header is
  patched after every frame, so the file stays playable even if interrupted.
- **Start/Stop TL video** buttons on the main page (with live status). One frame
  is appended per photo trigger; played back at `TIMELAPS_VIDEO_FPS` (default
  10) so a slow trigger interval becomes a fast timelapse.
- File is saved to the timelapse folder as `tl_<timestamp>.avi` and appears in
  the **SD card photos** list, downloadable via the browser (`/sd_get` serves
  `.avi` as `video/x-msvideo`).
- Web route `/tl_video?start|stop|status`. Config: `ENABLE_TIMELAPSE_VIDEO`,
  `TIMELAPS_VIDEO_FPS`, `TIMELAPS_VIDEO_PREFIX/SUFFIX` in `mcu_cfg.h`.
- Delivery is SD-download only (no SMB/FTP) - per the design choice; ESP32
  can't practically write to a Windows share, and this keeps it server-free.

## 1.1.2-xiao-ov5640.16 — 2026-08-14

### Added — browse/download SD photos from the web UI
- New **"SD card photos"** button (next to Download snapshot) opens `/sd_files`,
  a listing of the timelapse folder on the SD card with a download link and
  size for each file.
- New `/sd_get?path=...` route downloads a file as an attachment. Restricted to
  the timelapse folder with a path-traversal guard.

## 1.1.2-xiao-ov5640.15 — 2026-08-14

### Changed
- Minimum trigger (photo refresh) interval lowered from 10 s to **1 s**
  (`REFRESH_INTERVAL_MIN` in `mcu_cfg.h`).
- The per-photo timelapse SD-save messages ("Save TimeLaps photo to SD card",
  "Photo saved to SD card[. EXIF]", "Create folder for TimeLaps photos") are
  now routine messages (`AddEventRoutine`), so they're suppressed by default
  like the other periodic operational logs. SD-save **errors** still log
  normally.

### Note
- The SD-card init problem also occurred with OV3660 and OV2640 modules, i.e.
  it was never OV5640-specific - consistent with the root cause being the
  task-stack / GPIO21 issues rather than the camera. Filed upstream as
  https://github.com/prusa3d/Prusa-Firmware-ESP32-Cam/issues/145

## 1.1.2-xiao-ov5640.14 — 2026-08-14

### Fixed — task stack overflow (crash)
- The `CheckMicroSdCard` task crashed with a stack-canary/stack-overflow panic
  ("Stack canary watchpoint triggered (CheckMicroSdCar)"). Several FreeRTOS
  tasks had very small stacks (2000-3000 bytes); `AddEvent` (RTC clock read +
  String building + boot/error-log capture) needs more, so they overflowed and
  corrupted the heap - which can also wedge the SDMMC driver.
- Increased task stacks: CheckMicroSdCard 3000->5120, CaptureAndSendPhoto
  4400->6144, SystemNtpOtaUpdate 5200->6144, WiFiManagement 2700->4096,
  SerialCfg 2300->4096, Telemetry 2200->4096, WiFiWatchdog 2200->4096,
  SysLed 2000->3072 (~13 KB more RAM, plenty free).
- Reported upstream: https://github.com/prusa3d/Prusa-Firmware-ESP32-Cam/issues/145
  (task-stack overflow + XIAO GPIO21 LED/SD-CS pin overlap).

## 1.1.2-xiao-ov5640.13 — 2026-08-14

### Fixed — SD card (real root cause: early-boot timing)
- An isolated test sketch proved the card, pins and 1-bit SD_MMC all work
  perfectly (mounts at 20 MHz / 10 MHz / 400 kHz and in SPI mode, cardType=3,
  7680 MB) — but only when accessed a few seconds after boot. The firmware was
  mounting ~100 ms into boot with only 3 quick retries (all done by ~600 ms),
  and the card is not ready that early in this path.
- Fix: added an 800 ms settle delay before the first mount, and retry up to 10
  times over a several-second window (matching the known-good test), tearing
  down (`SD_MMC.end()`) and re-asserting pins before every attempt. New knobs
  in `mcu_cfg.h`: `SD_INIT_SETTLE_MS`, `SD_INIT_RETRY_DELAY_MS`,
  `SD_INIT_RETRY_COUNT`, `SD_INIT_HIGHFREQ_ATTEMPTS`.
- Note: the earlier GPIO21/LED fix (`.12`) is still correct and retained (that
  pin really is shared with the SD CS), it just wasn't the blocker on its own.

## 1.1.2-xiao-ov5640.12 — 2026-08-14

### Fixed — SD card (root cause found)
- **The status LED and the SD card share GPIO21 on the XIAO ESP32-S3 Sense.**
  GPIO21 is both the on-board user LED and the microSD chip-select (DAT3). The
  firmware blinked it as the status LED, holding the SD CS line and preventing
  the card from initializing (`cardType=0`) - on any card, on any board. The
  camera was unaffected because it never uses GPIO21.
- Fix: `sys_led` now honors `STATUS_LED_ENABLE`; when disabled it releases the
  pin as `INPUT_PULLUP` (held high) and never drives it. Set
  `STATUS_LED_ENABLE false` for the XIAO board, so GPIO21 stays high and the SD
  card works. Trade-off: no blinking status LED on the XIAO (it's physically
  the SD CS pin). Set it back to true only if you don't need the SD card.
- This is a documented XIAO ESP32-S3 Sense hardware conflict, not a card fault.

## 1.1.2-xiao-ov5640.11 — 2026-08-14

### Changed
- SD-init diagnostics now go through the logging system (`SystemLog.AddEvent`)
  instead of raw `Serial`, so the per-attempt mount messages, clock, and
  `cardType` are captured in the **boot log** and retrievable after boot via
  `bootlog;` / `/get_bootlog` (they used to scroll past before the serial
  monitor could catch them). Also logs the active SD pin map.

## 1.1.2-xiao-ov5640.10 — 2026-08-14

### Changed
- **Disabled the GitHub OTA cloud update** (this is bespoke firmware; checking
  the Prusa repo and flashing stock firmware over it is unwanted). New flag
  `ENABLE_OTA_CLOUD_UPDATE` (default false) guards `System_CheckNewVersion()`
  and `System_OtaCloudUpdate()`, so no GitHub contact happens on boot or via
  the web "Check for Updates" button. Local "Update from File" is unaffected.
- **SD init diagnostics**: confirmed the XIAO ESP32-S3 SD pins are correct
  (board variant: SCK=7/MOSI=9/MISO=8 -> SD_MMC CLK=7/CMD=9/D0=8). Refined the
  mount: 100 ms settle delay, no redundant `end()` before the first attempt,
  pins re-asserted between retries, and `cardType()` logged on failure to
  distinguish a bus/clock problem (CARD_NONE) from a FAT mount problem.

## 1.1.2-xiao-ov5640.9 — 2026-08-14

### Changed — more robust micro-SD init
- `MicroSd::InitSdCard()` now retries the mount and falls back to a slower,
  more reliable SDMMC clock (the XIAO ESP32-S3 Sense SD slot is frequently
  unreliable at the 20 MHz default). Configurable via `SD_INIT_RETRY_COUNT`,
  `SD_INIT_FREQ_KHZ`, `SD_INIT_FREQ_FALLBACK_KHZ` in `mcu_cfg.h`.
- Each attempt (and the clock used) is logged; on total failure the message
  now points at the two most common causes: card not seated, or not formatted
  FAT32 (cards >32 GB usually ship exFAT and must be reformatted).
- Optional `SD_INIT_FORMAT_IF_FAILED` (default false, **destructive**) to
  auto-format the card to FAT32 on mount failure.

## 1.1.2-xiao-ov5640.8 — 2026-08-14

### Added — autofocus verification / defocus test
- The **Release AF** button is now **"Relax lens (defocus)"** and sends the AF
  firmware's real release command (`0x3022 = 0x08`) via the ACK handshake,
  relaxing the VCM so a close subject visibly blurs. Pressing **Autofocus**
  then snaps it back sharp — a clear way to confirm AF is working. A short
  hint describing this test was added under the AF buttons.
- **Pause AF** now sends the real pause command (`0x3022 = 0x06`) instead of
  bare manual mode.
- After any AF button press the web UI polls `/af_status` ~8×/3 s so the
  `focusing -> focused` transition is visible in the status readout.
- Note: arbitrary manual VCM positioning is intentionally not implemented —
  neither Espressif's driver nor the popular ESP32 OV5640 libraries expose it
  safely, so only the firmware's documented release/pause commands are used.

## 1.1.2-xiao-ov5640.7 — 2026-08-14

### Fixed — autofocus now uses the correct firmware
- **Root cause of the AF failure: the firmware blob was corrupted.** The blob
  carried over from the reference project was 4332 bytes with a stray `0x80`
  byte inserted roughly every 16 bytes; the real OV5640 AF firmware is 4077
  bytes. The first bytes matched (so the SRAM read-back looked correct) but the
  8051 loaded garbage and hung at status `0x7F`.
- Replaced the blob with Espressif's authoritative firmware
  (`espressif/esp32-camera` `sensors/private_include/ov5640_af_firmware.h`,
  4077 bytes) and re-ported the load / command sequence faithfully from their
  `sensors/ov5640_af.c`:
  - Firmware download uses no clock-register manipulation (the earlier
    `0x3004` clock-enable guess was unnecessary and has been removed).
  - Single / continuous focus use Espressif's exact command handshake
    (`0x3022`/`0x3023` ACK protocol); pause/release set manual mode.
- The library's `esp_camera_af_*` API was confirmed to be compiled out as
  7-8 byte stubs (`CONFIG_CAMERA_AF_SUPPORT` off), so driving the sensor
  directly is required.

## 1.1.2-xiao-ov5640.6 — 2026-08-14

### Added — nuanced log routing
- **Boot log**: all messages are captured to an in-RAM buffer until boot
  finishes (`MarkBootComplete()` at the end of `setup()`), so the startup /
  autofocus messages can be read without the runtime flood. View via serial
  `bootlog;` or web `/get_bootlog` (button "Boot log" in the System section).
- **Error log**: errors and warnings are kept in a size-capped ring buffer.
  View via serial `errorlog;` / web `/get_errorlog` (button "Error log");
  clear via serial `clearerrorlog;`.
- **Routine message switch**: the high-frequency operational messages (photo
  capture, upload cycle, telemetry, periodic WiFi status) are now logged via
  `AddEventRoutine()` and can be turned on/off at runtime — serial
  `routinelog:0/1;`, web `/routine_log?on|off`, or the "Routine log messages"
  toggle in the System section. Default is set by `LOG_ROUTINE_MESSAGES_DEFAULT`
  in `mcu_cfg.h` (**default: off**, so boot/error logs stay readable).
  Buffer sizes: `LOG_BOOT_BUFFER_MAX`, `LOG_ERROR_BUFFER_MAX`.

## 1.1.2-xiao-ov5640.5 — 2026-08-14

### Fixed / Changed
- The bundled esp32-camera library (core 3.3.11) is built with
  `CONFIG_CAMERA_AF_SUPPORT` **disabled**, so `esp_camera_af_is_supported()`
  always returns false ("Sensor does not support autofocus") even though the
  OV5640 is detected. The native driver AF path is therefore unusable here.
- Reverted to a manual AF firmware upload (via `sensor->set_reg`/`get_reg`), now
  with the missing pieces the driver would otherwise handle:
  - Explicitly enable the AF MCU clock + program-memory clock
    (reg 0x3004 bits 6:5) — the earlier `0x7F` "stuck in startup" was the MCU
    never being clocked.
  - Read back the first SRAM bytes after upload and log them vs expected, to
    verify the firmware actually lands in the sensor (diagnostic).
  - Extended the idle-wait to 5 s; AF status now also reports "startup".

## 1.1.2-xiao-ov5640.4 — 2026-08-14

### Fixed
- **Autofocus firmware load timed out (`0x3029 = 0x7F`, stuck in startup).**
  The hand-rolled firmware upload never reached the idle state. Discovered the
  bundled esp32-camera driver (core 3.3.11) already ships a native, tested
  OV5640 autofocus implementation (`esp_camera_af.h`: `esp_camera_af_init`,
  `esp_camera_af_trigger`, `esp_camera_af_get_status`, ...).

### Changed
- Rewrote `ov5640_af.cpp` as a thin wrapper over the driver's `esp_camera_af_*`
  API. Removed the embedded ~4.3 KB AF firmware blob and all manual SCCB
  register/clock handling (the driver does the firmware download and command
  sequence itself). `OV5640_LoadAfFirmware()` now just calls
  `esp_camera_af_init()`; support is detected via `esp_camera_af_is_supported()`.
  - Single = `esp_camera_af_trigger`; Continuous = AUTO mode;
    Pause = MANUAL mode; Release = manual position / AF off.

## 1.1.2-xiao-ov5640.3 — 2026-08-14

### Fixed
- **Autofocus reported "unavailable".** The AF module talked to the OV5640 over
  a separate Arduino `Wire` (I2C) bus, which conflicts with the SCCB bus the
  esp_camera driver owns on the ESP32-S3 — the firmware upload silently failed
  and the status poll timed out. Rewrote `ov5640_af.cpp` to access AF registers
  through the camera driver (`sensor->set_reg` / `get_reg`), the same channel
  used for streaming. Removed `OV5640_InitBus()` / `Wire` usage;
  `OV5640_LoadAfFirmware()` now takes the `sensor_t*` handle.
- Added diagnostics: the detected sensor PID and the AF status register value on
  a load timeout are now logged.

## 1.1.2-xiao-ov5640.2 — 2026-08-14

### Added
- Higher OV5640 capture resolutions in the web UI resolution dropdown:
  - `7` = FHD 1920x1080
  - `8` = QXGA 2048x1536
  - `9` = QSXGA 2592x1944 (5 MP, full sensor)
  - Mapped in `Camera::TransformFrameSizeDataType()`, `GetFrameSizeWidth()`,
    `GetFrameSizeHeight()` (`camera.cpp`) and the dropdown in `WebPage.h`.
- Firmware variant identification (`FW_VARIANT`, `FW_VARIANT_VERSION` in
  `mcu_cfg.h`); surfaced at boot (serial) and in the web System info.
- This CHANGELOG.md.

## 1.1.2-xiao-ov5640.1 — 2026-08-14

Initial custom variant, based on upstream 1.1.2.

### Added
- **OV5640 autofocus support** (`ov5640_af.h` / `ov5640_af.cpp`): uploads the
  on-sensor 8051 AF firmware over SCCB after camera init and exposes
  single / continuous / pause / release / status commands.
  - Enabled via `ENABLE_OV5640_AUTOFOCUS` in `mcu_cfg.h`.
  - Firmware (re)loaded on boot and after each camera re-init
    (`Camera::InitAutofocus()` in `camera.cpp`).
  - Web routes `/af_single`, `/af_continuous`, `/af_pause`, `/af_release`,
    `/af_status` (`WebServer.cpp`).
  - Autofocus buttons and live status readout on the main web page
    (`WebPage.h`).
  - XCLK raised to 16 MHz when autofocus is enabled (OV5640 recommendation).
- **Boot directly as a WiFi client (STA) with DHCP — no configuration AP.**
  - `WIFI_FORCE_STA_CREDENTIALS` / `WIFI_FORCE_STA_SSID` / `WIFI_FORCE_STA_PASS`
    in `mcu_cfg.h` (set to your own network before building).
  - Credentials are provisioned into EEPROM on boot if they differ, the WiFi
    config flag is set, and the service AP is disabled
    (`WiFiMngt::LoadCfgFromEeprom()` in `wifi_mngt.cpp`).
  - Factory default `FACTORY_CFG_ENABLE_SERVICE_AP` changed to `0`.

### Notes
- The OV5640 is auto-detected by the esp32-camera driver (PID 0x5640); the
  XIAO Sense pin map was already correct.
- To revert to upstream AP-based WiFi provisioning, set
  `WIFI_FORCE_STA_CREDENTIALS false`. To disable autofocus, set
  `ENABLE_OV5640_AUTOFOCUS false`.

---

## Template for new entries

```
## 1.1.2-xiao-ov5640.N — YYYY-MM-DD

### Added / Changed / Fixed / Removed
- ...
```
