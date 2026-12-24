# Hardware tips

[← Back to the overview](../README.md)

- [What each board has](#boards)
- [microSD card](#sd_card)
- [Protective film and cooling](#cooling)
- [Manual focus](#man_focus)
- [External temperature sensor DHT22/DHT11](#ext_temp)

<a name="boards"></a>
## What each board has

| Board | Support | Stream | microSD | Flash LED | FW update | DHT22/DHT11 | Live video |
|---|---|---|---|---|---|---|---|
| Seeed Studio XIAO ESP32-S3 Sense | Full | Yes | Yes | External | Yes | Yes | Yes |
| Ai-Thinker ESP32-cam | Full | Yes | Yes | Board/Ext | Yes | Yes | No |
| ESP32-S3-EYE 2.2 | Full | Yes | Yes | External | Yes | Yes | No |
| Freenove ESP32-Wrover cam | Full | Yes | No | External | Yes | Yes | No |
| Freenove ESP32-S3-Wroom | Full | Yes | Yes | Board/Ext | Yes | Yes | No |
| ESP32-S3-CAM | Full | Yes | Yes | Board/Ext | Yes | Yes | No |
| M5Stack Unit CamS3 | Full | Yes | Yes | No | Yes | No | No |
| M5Stack Timer Camera | Full | Yes | No | No | Yes | No | No |
| ESP32-S3-DEV-CAM | in progress | | | External | | | No |

"Full" is the support of the original firmware. This fork is tested only on the XIAO ESP32-S3 Sense with OV5640.

<a name="sd_card"></a>
## microSD card

Use a **high-endurance** microSD card (the kind sold for dash cams). Format it FAT32 with the SD Association's
[SD Card Formatter](https://www.sdcard.org/downloads/formatter/), not with Windows.

The firmware fixes in the changelog make any card mount on the XIAO. But ordinary cards still sometimes failed to start
at boot or needed formatting after a lot of timelapse writing; a high-endurance card ended that. If a card becomes
corrupt, the **System** tab has **Recover / Reformat SD**.

- **ESP32-S3 boards:** the card can be inserted and removed while the camera runs.
- **ESP32 boards** (Ai-Thinker ESP32-cam, ...): the card is detected only during the start. Insert it before switching
  the camera on, or restart the camera.

<a name="cooling"></a>
## Protective film and cooling

New camera modules have a protective film on the lens. Remove it.

<img src="cam_prot_film.jpg" width=50% height=50%>

The camera module is usually not attached to anything and can overheat. This can damage it permanently: the image gets a
purple tint. Attach the module to the microSD card socket with double-sided tape, ideally thermal tape.

<img src="cam_thermal.jpg" width=50% height=50%>

For the XIAO ESP32-S3 Sense with OV5640 there is a [printable case for the Core One](../hardware/core-one-case/README.md)
with a seat for the camera and room for heatsinks.

<a name="man_focus"></a>
## Manual focus

Camera modules are usually focused correctly. The OV5640 with an autofocus module focuses itself (tab **Focus & zoom**).
Modules with a fixed lens can be focused by hand, e.g. with these
[tools](https://www.printables.com/cs/model/877739-esp32-cam-ov2640-focus-adjustment-wrench).

<img src="focus_2.jpg" width=40% height=40%>

Hold the camera in a holder, put the wrench on the lens and turn it gently by a few degrees. Check the difference.

**WARNING: manual focusing can damage the camera module permanently!**

<a name="ext_temp"></a>
## External temperature sensor DHT22/DHT11

The firmware supports a **DHT22** or **DHT11** sensor. Connect it as described in the board guide. Once switched on
in the **Temperature** tab, the camera reads temperature and humidity every 30 seconds.

<img src="Sensori-DHT11-e-DHT22.jpg" width=40% height=40%>

|                   | DHT11        | DHT22            |
|-------------------|--------------|------------------|
| Operating voltage | 3–5 V        | 3–5 V            |
| Max. current      | 2.5 mA       | 2.5 mA           |
| Temperature range | 0–50 °C ± 2 °C | −40–80 °C ± 0.5 °C |
| Humidity range    | 20–80 % ± 5 % | 0–100 % ± 2–5 %  |
| Sampling rate     | 1 Hz         | 0.5 Hz           |

Use the **module**, not the bare sensor. The module has the **4.7 kΩ** resistor that the one-wire bus needs. With the
bare sensor, add a 4.7 kΩ resistor as in the schematic below. **Power the module with 3.3 V**, otherwise it can damage
the camera board.

<img src="DHT22-Schematic.png" width=40% height=40%>
