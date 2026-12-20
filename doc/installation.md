# Installation

[← Back to the overview](../README.md)

- [Release files](#release_files)
- [Update a camera with the web update](#web_update)
- [First installation over USB](#flash_fw)
- [Flash in the browser](#browser_flash)
- [Build from source](#build)

<a name="release_files"></a>
## Release files

Each [release](../../../releases/latest) has these files:

| File | Use |
|---|---|
| `XIAO_ESP32S3_WebRTC_<version>_web-update.bin` | XIAO ESP32-S3 Sense with live video, for the web update |
| `XIAO_ESP32S3_WebRTC_<version>_usb-flash-0x0.bin` | XIAO with live video, complete image for USB at address 0x0 (**clears the settings**) |
| `XIAO_ESP32S3_WebRTC_<version>_elf.zip` | Only for the analysis of a crash dump, see [Logs and troubleshooting](troubleshooting.md#crash) |
| `<board>.bin` | Firmware of a board without live video, for the web update (names in the [overview](../README.md#which-file-for-my-board)) |
| `<board>.zip` | Bootloader, partition table and firmware of a board for the first installation over USB |

The release files contain no Wi-Fi data. The workflow [`.github/workflows/release.yml`](../.github/workflows/release.yml)
builds them for each tag `v*`.

<a name="web_update"></a>
## Update a camera with the web update

For a camera that already runs this firmware:

1. Download the `.bin` file for your board (see the table in the [overview](../README.md#which-file-for-my-board)).
2. Open the web page of the camera, tab **System**, select the file and click **Update from File**.
3. Reboot the camera.

The settings are kept and the camera stays paired with Prusa Connect. If the upload stops or ends with an error,
reboot the camera and upload the file again.

- **XIAO: from the Arduino build to the live video build** works the same way. Both use the same partitions
  (`default_8MB`).
- **Rollback (live video build):** a new firmware counts as good only after it has run with Wi-Fi. If it crashes before
  that, the camera starts the previous firmware again at the next start.
- **Update from the cloud** is switched off in this fork (`ENABLE_OTA_CLOUD_UPDATE` in `mcu_cfg.h`): the cloud only
  has the original Prusa firmware.

<a name="flash_fw"></a>
## First installation over USB

Each board is flashed differently. The [board guide](../README.md#which-file-for-my-board) has the addresses, the
commands for esptool (Linux/macOS) and the Flash Download Tool (Windows).

**XIAO with live video:** the file `*_usb-flash-0x0.bin` holds everything. Flash it at address 0x0:

```
esptool.py --chip esp32s3 -p /dev/ttyACM0 -b 921600 write_flash 0x0 XIAO_ESP32S3_WebRTC_<version>_usb-flash-0x0.bin
```

This clears the settings (Wi-Fi, token). For an update, use the web update instead.

<a name="browser_flash"></a>
## Flash in the browser

You can also flash with ESP Tool in the browser (Chrome, Edge): https://espressif.github.io/esptool-js/

**This does not work with the Ai-Thinker ESP32-cam.**

Set the baud rate from the board guide (921600) and select the serial port of the board. Click **Add File** and add each
`.bin` file with the **flash address** from the board guide. For the first installation click **Erase Flash**, then
**Program**. The screenshots show the Freenove Wrover board:

<img src="ESPToolConnect.jpg" width=50% height=50%>

<img src="ESPTool.png" width=50% height=50%>

<img src="ESPToolFinish.jpg" width=50% height=50%>

<a name="build"></a>
## Build from source

There are two builds of the same source code in [`ESP32_PrusaConnectCam/`](../ESP32_PrusaConnectCam):

| Build | Boards | Live video | How |
|---|---|---|---|
| ESP-IDF build | XIAO ESP32-S3 Sense | Yes | [`idf/README.md`](../idf/README.md) (ESP-IDF 6.1.1) |
| Arduino build | all boards | No | Arduino IDE or `fw_build.sh` (below) |

The live video needs settings of the ESP-IDF framework (DTLS-SRTP, larger CPU caches) that the precompiled Arduino core
does not have. That is why it has its own build.

### Versions

The tested versions (the same as in `fw_build.sh`):

- [Arduino IDE 2.3.11](https://www.arduino.cc/en/software) or [arduino-cli 1.6.1](https://github.com/arduino/arduino-cli)
- Board support [arduino-esp32 4.0.0](https://github.com/espressif/arduino-esp32)
- [AsyncTCP 3.6.1](https://github.com/ESP32Async/AsyncTCP)
- [ESPAsyncWebServer 3.12.1](https://github.com/ESP32Async/ESPAsyncWebServer)
- [ArduinoJson 7.4.3](https://github.com/bblanchon/ArduinoJson)
- [UniqueID 1.3.0](https://github.com/ricaun/ArduinoUniqueID)
- [DHTnew 0.5.5](https://github.com/RobTillaart/DHTNew)
- [WebSockets 2.7.2](https://github.com/Links2004/arduinoWebSockets) (Library Manager: WebSockets by Markus Sattler)
- nanopb 0.4.9.3 is part of the source code (`src/nanopb`), it is not installed.

### With fw_build.sh (Linux, WSL)

The script installs the versions above and builds all boards, or only the boards you name:

```
wget https://github.com/arduino/arduino-cli/releases/download/v1.6.1/arduino-cli_1.6.1_Linux_64bit.tar.gz
tar -zxvf arduino-cli_1.6.1_Linux_64bit.tar.gz arduino-cli
sudo apt-get install zip python3 python3-serial
./fw_build.sh                  # all boards
./fw_build.sh xiao-esp32-s3    # only the XIAO (names of the build folders in the script)
```

The files are in `build/output/`.

### With the Arduino IDE

1. **File** → **Preferences** → **Additional boards managers URLs**:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools** → **Board** → **Boards Manager...**: install **esp32** by **Espressif Systems** in version 4.0.0.
3. **Sketch** → **Include Library** → **Manage Libraries...** (Ctrl+Shift+I): install the libraries above in these versions.
4. Select your board in `ESP32_PrusaConnectCam/mcu_cfg.h`: set exactly one of these to `true`:

   ```c
   #define AI_THINKER_ESP32_CAM            false
   #define ESP32_WROVER_DEV                false
   #define CAMERA_MODEL_ESP32_S3_DEV_CAM   false
   #define CAMERA_MODEL_ESP32_S3_EYE_2_2   false
   #define CAMERA_MODEL_XIAO_ESP32_S3_CAM  true
   #define CAMERA_MODEL_ESP32_S3_CAM       false
   #define ESP32_S3_WROOM_FREENOVE         false
   #define M5STACK_TIMERCAMERA             false
   #define ESP32_M5_UNIT_CAMS3             false
   ```

5. Set the board options from the board guide (XIAO: board `XIAO_ESP32S3`, PSRAM `OPI`, flash `8MB`, partition
   `default_8MB`) and upload.

**Wi-Fi data in the firmware:** not needed, the camera is set up over its service AP. If you want to build them in,
see `WIFI_FORCE_STA_CREDENTIALS` in `mcu_cfg.h`. Do not share such a firmware file.
