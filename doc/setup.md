# Setup

[← Back to the overview](../README.md)

- [Connect the camera to Prusa Connect](#prusa_connect)
- [The web interface](#web_ui)
- [Service AP](#service_ap)
- [Reset the configuration to factory settings](#factory_cfg)
- [Status LED](#status_led)

<a name="prusa_connect"></a>
## Connect the camera to Prusa Connect

**In Prusa Connect:**

1. Open [https://connect.prusa3d.com](https://connect.prusa3d.com) and log in.
2. Select the printer for the camera and open the **Camera** tab.
3. Click **Add new other camera**. A new camera appears in the list, you can give it a name.
4. Copy the **token** of the camera. You need it in step 9.

<img src="connect_1.jpg" width=50% height=50%>
<img src="connect_2.jpg" width=50% height=50%>

**On the camera:**

5. Connect the camera to a USB power supply. After a moment it opens its own Wi-Fi network (the [service AP](#service_ap))
   `ESP32_camera_<UID>`.
6. Connect your computer or phone to this network with the password **12345678**. A "No Internet" warning is normal.
7. Open http://192.168.0.1 (or http://prusa-esp32cam.local).
8. Tab **Wi-Fi**: enter the name and password of your Wi-Fi network and click **Save & Connect**.

   <img src="connect_4.jpg" width=50% height=50%>

9. Tab **Camera**: paste the token and click **Save**. Wait until the token is saved.

   <img src="connect_3.jpg" width=50% height=50%>

10. In the same tab set the **resolution** (the default is the lowest) and the **trigger interval**, then click
    **Save**. **Refresh snapshot** shows a new photo.
11. Tab **Authentication**: switch on the login and set your own password (default admin:admin).
    See [Security](security.md).

The camera now sends photos to Prusa Connect. On the XIAO with the live video build, the live view in Prusa Connect
and in the Prusa app shows video, see [Video](video.md#webrtc).

<a name="web_ui"></a>
## The web interface

The home page shows the last photo. **Start stream** shows the [MJPEG stream](video.md#stream) in its place.

| Tab | Contents |
|---|---|
| **Camera** | Prusa Connect token (shown masked, only the first 2 characters), fingerprint, trigger interval; image quality, photo and stream resolution, brightness, contrast, saturation, rotation, mirror and flip; LED light and flash, flash duration, saving the photos to the microSD card; exposure, gain and white balance (automatic or manual), exposure lock, sensor corrections; saving and restoring the settings as a preset |
| **Focus & zoom** | Autofocus of the OV5640 with an autofocus module: focus now, continuous focus, hold focus, release the lens, status. Digital zoom and the position of the zoomed image (pan/tilt); the maximum depends on the photo resolution |
| **Timelapse** | Timelapse video (MJPEG-AVI on the microSD card, one frame with each photo): start and stop, the recording so far plays in the page. Files on the microSD card: download and delete. **Delete the oldest videos when the card is almost full** (on by default): below 512 MB the oldest videos are deleted until 1 GB is free (small cards: 1/16 and 1/8 of the card); the newest video and photos are kept. **Record every print**: over PrusaLink (IP address and API key of the printer) the recording starts when the printing really starts (not with levelling and heating) and stops at the end of the print; an OV5640 with autofocus focuses before it |
| **Wi-Fi** | Wi-Fi network, static IP address, switching off the service AP. Wi-Fi Enterprise (WPA2-Enterprise, PEAP-MSCHAPv2, without certificate) is **experimental and not tested** |
| **Authentication** | Login for the web page (default admin:admin) |
| **System** | Status of Prusa Connect (HTTP and Socket.IO), Wi-Fi, uptime, MCU temperature, free RAM and PSRAM, firmware version, variant and build. microSD card: status, size, use, **Recover / Reformat SD**. Hostname (mDNS). Firmware update from a file. Log level and logs (**Get logs**, **Boot log**, **Error log**) |
| **Temperature** | External sensor DHT22/DHT11, see [Hardware tips](hardware.md#ext_temp) |

<a name="service_ap"></a>
## Service AP

> [!NOTE]
> If the service AP does not work for you and you know a serial console (screen, minicom, ...), use the
> [serial console](api.md#serial_cfg).

After the start, the camera opens its own Wi-Fi network for the setup:

- Name (SSID): `ESP32_camera_<UID>`, where UID is the first three digits of the MCU ID
- Password: **12345678**
- Address: http://192.168.0.1 or http://prusa-esp32cam.local (mDNS)

With a configured Wi-Fi network, the camera connects to it and keeps the service AP on for **5 minutes** after each
start. The service AP then switches off if no device is connected to it. After the first setup, use the camera's address
in your own network.

If the camera cannot connect to the configured network (network not available, wrong password), the service AP stays
on. After 3 failed attempts the camera tries again every 28 seconds, so that the service AP is easy to find.

<a name="factory_cfg"></a>
## Reset the configuration to factory settings

Each board uses a different pin for the reset; the [board guide](../README.md#which-file-for-my-board) names it.

1. Connect the reset pin to ground.
2. Connect the power supply.
3. Wait 10 seconds until an LED starts blinking (see the board guide).
4. Disconnect the pin from ground. The LED stops blinking and the configuration is reset.

The [serial console](api.md#serial_cfg) command `resetcfg;` does the same: the camera restarts and resets the
configuration during the start.

<a name="status_led"></a>
## Status LED

The status LED shows the state of the camera. Its position on the board is in the board guide. It is on during the
start, then it blinks:

| Interval | State |
|---|---|
| 400 ms | Service AP only |
| 800 ms | Connecting to the Wi-Fi network |
| 4000 ms | Connected to the Wi-Fi network |
| 100 ms | Error |

The start takes about 15–20 seconds.
