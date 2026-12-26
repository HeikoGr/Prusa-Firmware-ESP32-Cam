# Web API and serial console

[← Back to the overview](../README.md)

- [Web API](#rest)
- [Serial console](#serial_cfg)

<a name="rest"></a>
## Web API

Replace `IP` with the address of the camera. With the login switched on (tab **Authentication**), every request needs it.

### Photo and stream

| Command | Description |
|---|---|
| `http://IP/action_capture` | Take a photo |
| `http://IP/action_send` | Take a photo and send it to Prusa Connect |
| `http://IP/saved-photo.jpg` | The last photo |
| `http://IP/stream.mjpg` | MJPEG stream (up to three viewers) |
| `http://IP/stream_stop` | Stop all streams |
| `http://IP/stream_stop?id=N` | Stop one stream |

### Camera

| Command | Description |
|---|---|
| `http://IP/light?on`, `?off` | LED light on/off |
| `http://IP/flash?on`, `?off` | Flash on/off |
| `http://IP/zoom?level=N` | Digital zoom |
| `http://IP/pantilt?pan=X&tilt=Y` | Position of the zoomed image (`&save` keeps it) |
| `http://IP/lock_exposure` | Lock the exposure to the current level |
| `http://IP/cam_save` | Save the camera settings as a preset |
| `http://IP/cam_load` | Load the saved preset |
| `http://IP/af_single` | Autofocus now (OV5640 with autofocus) |
| `http://IP/af_continuous` | Continuous autofocus |
| `http://IP/af_pause` | Hold the focus |
| `http://IP/af_release` | Release the lens |
| `http://IP/af_status` | Autofocus status |

### Timelapse and microSD card

| Command | Description |
|---|---|
| `http://IP/tl_video?start` | Start the timelapse video (`?stop`, `?status`) |
| `http://IP/tl_frame?n=0` | One frame of the running or last timelapse |
| `http://IP/sd_list` | Files on the microSD card |
| `http://IP/sd_get?path=...` | Download a file of the timelapse folder |
| `http://IP/prusalink_status` | Printer state over PrusaLink |
| `http://IP/pl_thumb` | Preview image (PNG) of the current print |
| `http://IP/pl_auto?on`, `?off` | Record every print on/off |
| `http://IP/set_bool?timelapse_clean=true`, `=false` | Delete the oldest videos when the card is almost full |

### System

| Command | Description |
|---|---|
| `http://IP/status` | JSON: photo, stream, printer, timelapse (`tl_err`: why the last recording failed), live video (`webrtc`), values of the printer (`pl`: temperatures, progress, times) |
| `http://IP/get_logs` | Log of the current start |
| `http://IP/get_bootlog` | Log of the start |
| `http://IP/get_errorlog` | Warnings and errors of the current start |
| `http://IP/get_temp` | Temperature of the external sensor |
| `http://IP/get_hum` | Humidity of the external sensor |
| `http://IP/action_reboot` | Restart the camera |

### Requests from other web sites

Requests from another web site (a page in the browser that calls the camera: header `Sec-Fetch-Site: cross-site` or a
foreign `Origin`) get **403**, except `stream.mjpg` and `saved-photo.jpg`. Scripts and tools such as curl or Home
Assistant send no such header and are not affected. See [Security](security.md).

<a name="serial_cfg"></a>
## Serial console

The basic settings can also be made over the serial console: **115200 8N1**.

Syntax: command, `:`, value, `;`, line end (`\n`, `\r`, `\n\r` or `\r\n`). Example: `setwifissid:MyNetwork;`

| Command | Description |
|---|---|
| `setwifissid` | Wi-Fi network name |
| `setwifipass` | Wi-Fi password |
| `wificonnect` | Connect to the Wi-Fi network |
| `setauthtoken` | Token for Prusa Connect |
| `mcureboot` | Restart the camera |
| `resetcfg` | Reset the configuration to factory settings and restart (the same as the reset pin) |
| `commandslist` | List all commands |
| `getwifimode` | Wi-Fi mode: STA/AP/AP+STA |
| `getwifistastatus` | Wi-Fi status: connected, disconnected, connecting... |
| `getwifistaip` | IP address in the Wi-Fi network |
| `getserviceapssid` | Name of the service AP |
| `otaupdate` | Start the OTA update |
| `resolution` | Photo resolution, index 0–8 (`commandslist;` lists them) |
| `photoquality` | Photo quality |
| `setflash` | Flash on/off |
| `setlight` | LED light on/off |
| `loglevel` | Log level: 0 = error, 1 = warning, 2 = info, 3 = verbose |

Basic setup:

```
setwifissid:SSID;
setwifipass:PASSWORD;
wificonnect;
setauthtoken:TOKEN;
mcureboot;
```
