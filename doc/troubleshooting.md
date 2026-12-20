# Logs and troubleshooting

[← Back to the overview](../README.md)

- [Logs](#logs)
- [Crash dump](#crash)
- [Common problems](#issue)

<a name="logs"></a>
## Logs

- **System** tab: **Get logs** (current start), **Boot log** (the start), **Error log** (warnings and errors). The log
  level is set there too.
- With a microSD card (FAT32), the logs are also saved on the card: one file per start (`SysLog_0000.log`,
  `SysLog_0001.log`, ...), each up to 1 MB, the 100 newest files are kept. The largest tested card has 32 GB.
- The [serial console](api.md#serial_cfg) (115200 8N1) shows the log too.

<a name="crash"></a>
## Crash dump

**Live video build only.** After a crash, the log of the next start has a summary of the crash:

```
Crash dump: task ..., PC ..., ELF ...
Crash backtrace: ...
```

The addresses are resolved with the ELF file of the same firmware (`*_elf.zip` in the release, or
`idf/build/ESP32_PrusaConnectCam.elf` of your own build). The ELF id in the log must match the file:

```
xtensa-esp32s3-elf-addr2line -pfiaC -e ESP32_PrusaConnectCam.elf <addresses>
```

A firmware that crashes before it has run with Wi-Fi is replaced by the previous one at the next start (rollback).
More in [`idf/README.md`](../idf/README.md).

<a name="issue"></a>
## Common problems

| Problem | Solution |
|---|---|
| Connecting to the service AP fails with an authentication error | Erase the flash of the board and flash the firmware again (board guide). |
| After the first installation, the login admin/admin does not work | [Reset the configuration](setup.md#factory_cfg). |
| Prusa Connect answers **400** | Create a new camera in Prusa Connect and enter its token in the camera. |
| Prusa Connect answers **404** | The printer is probably switched off. It must be on for the photos to be uploaded. |
| Live video over mobile data does not start at once | Normal: wait 20–40 s, the app tries again. See [Video](video.md#webrtc). |
| Update from the cloud fails in versions 1.1.x (`HTTP error: connection refused`) | GitHub changed the certificate of its server. Update with the file: download it from the release, tab **System**, **Update from File**. If the upload stops, restart the camera and try again. The settings are kept. |
| **ESP32-S3 boards with version 1.1.2** (ESP32-S3-EYE 2.2, ESP32-S3-CAM): the camera restarts a few seconds after the start when a microSD card is inserted | Remove the card before the update, or flash over USB. |
| The microSD card is not found or is corrupt | See [microSD card](hardware.md#sd_card); tab **System**, **Recover / Reformat SD**. |
