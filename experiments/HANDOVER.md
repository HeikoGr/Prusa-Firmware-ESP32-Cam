# Übergabe: Live-Video (H.264 / WebRTC) für die XIAO-Kamera in Prusa Connect

Stand: 18.12.2026, Branch `experiment/h264-test` (Commit `506de8e` und älter), nichts davon gepusht.
Diese Datei ist der Einstieg für eine neue Sitzung. Details stehen in den README-Dateien der beiden Projekte.

## Ziel

Die Prusa App bzw. Prusa Connect zeigt für die eigene XIAO ESP32-S3 Sense + OV5640 bisher nur Fotos. Ziel ist ein
Live-Stream in der App. Die App nutzt **WebRTC mit H.264**. Signalisiert wird über den Socket.IO-Server
`camera-signaling.prusa3d.com`, über den die Firmware schon heute angebunden ist.

## Stand in Kürze

| Schritt | Ergebnis |
|---|---|
| Kommt die WebRTC-Anfrage von Prusa an? | **Ja.** Probe-Firmware, Branch `experiment/webrtc-probe` (siehe unten) |
| H.264 in Software auf dem ESP32-S3 | **320×240 mit 15 fps** möglich, 480×320 mit 7 fps, 640×480 startet nicht (`experiments/h264-test`) |
| WebRTC zum Browser im LAN | **Läuft:** 320×240, 12 fps, rund 300 kbit/s, 0 Paketverluste (`experiments/webrtc-lan`) |
| Antwort auf Prusas WebRTC-Anfrage | **offen**, der nächste Schritt |
| Einbau in die normale Firmware | offen, verlangt den Umbau auf „Arduino als ESP-IDF-Komponente“ (Grund unten) |

## Gerät und Test-Ablauf

- Kamera im LAN: `192.168.178.144` (`prusa-esp32cam.local`). Sie hängt nicht per USB an diesem Rechner.
- Normale Firmware: `1.1.4-xiao-ov5640.53`, Branch `xiao-esp32s3-ov5640`, liegt auf dem Fork als `xiao-esp32s3-ov5640` und `master`.
  Status: `/status`, Log: `/get_logs`.
- **Testfirmwares** (ESP-IDF) werden über das normale Web-Update der Kamera eingespielt und sind bewusst **nicht als
  gültig markiert** (Bootloader-App-Rollback). Jeder Neustart springt auf die vorige Firmware zurück: ein Absturz,
  60 s ohne WLAN, Ablauf des Timers (h264-test 30 min, webrtc-lan 60 min) oder `/reboot`.
  Eine Testfirmware hat kein eigenes OTA. Vor dem nächsten Einspielen muss deshalb erst `/reboot` kommen.
- Die Testfirmwares lesen die WLAN-Daten **nur lesend** aus dem NVS der normalen Firmware (Namespace und Blob
  `eeprom`; SSID ab 130 mit Längenbyte, max. 33; Passwort ab 163, max. 64). Sie schreiben nichts.
- Solange eine Testfirmware läuft, gibt es keinen Zeitraffer und keine Fotos an Prusa Connect. Das Einspielen während
  eines Drucks ist mit dem Nutzer abgesprochen.
- Bewährt hat sich: Während eines Tests fragt eine Schleife im Hintergrund `/status` und `/log` (bzw. `/` bei h264-test)
  alle 3–4 s per curl ab und speichert sie. So bleiben die Ergebnisse auch bei einem Absturz erhalten.
- Fertige Binärdateien liegen in `build/` (gitignored), z. B. `build/XIAO_ESP32S3_webrtc-lan3_web-update.bin`.

## Werkzeuge

- ESP-IDF **v6.1.1** unter `~/esp/esp-idf-v6.1.1`, Tools in `~/.espressif`. Aktivieren mit `. ~/esp/esp-idf-v6.1.1/export.sh`.
- Arduino-Firmware: `/home/develop/.cache/prusa-pr-build/arduino-cli --config-file /home/develop/.cache/prusa-pr-build/arduino-cli.yaml`
  (Core esp32:esp32 4.0.0, baut auf ESP-IDF 6.1.1 auf). Das FQBN steht in der Session-Historie bzw. im README der Firmware.
- `experiments/h264-test/setup-esp_h264.sh` erzeugt `experiments/h264-test/components/esp_h264`: espressif/esp_h264 1.5.2
  mit `esp_h264-tune.patch`. Das Verzeichnis ist gitignored, `webrtc-lan` nutzt es mit.

## Erkenntnisse (wichtig für alles Weitere)

**Kamera (OV5640, YUV422):** Der Treiber taktet den Sensor im YUV-Modus sehr niedrig (QVGA: SYSCLK 16 MHz → 7,9 fps).
`sensor->set_pll(s, 0, 24, 1, 0, 1, 1, 1, 6)` ergibt SYSCLK 48 MHz und PCLK 16 MHz, also **23,7 fps bei 320×240**, das Bild bleibt sauber.
Mit Binning gilt: fps = SYSCLK / (2060 × 984). QVGA braucht PCLK ≥ SYSCLK/3. VGA braucht PCLK = SYSCLK
(VGA 32/32 ergibt 14,5 fps). Für die PLL-Argumente siehe `camera_set_pll()` in `h264-test/main/main.c`.

**Encoder (esp_h264 1.5.2 = openh264, nur vorkompiliert):**
- Die größeren CPU-Caches (I 32 KB, D 64 KB, Zeile 64 B) machen ihn **2,1× schneller**: QVGA 137 → 60 ms pro Bild.
- Mehrere Threads (`iMultipleThreadIdc` > 1) liefern keine Daten und verlieren internes RAM, bis zum Absturz. Nicht weiterverfolgen.
- 640×480 bricht bei der Initialisierung mit -2 ab, auch mit viel freiem internem RAM. Die Ursache steckt in der
  vorkompilierten Bibliothek, ihre Log-Texte wurden entfernt. Selbst wenn es liefe, wären nur etwa 3–4 fps drin. Nicht weiterverfolgen.
- I420 mit eigener Umwandlung (5 ms) ist etwas schneller als YUYV mit Umwandlung im Encoder.
- In der WebRTC-Firmware braucht der Encoder 78 statt 60 ms, vermutlich weil sich PSRAM und Netzwerk die Bandbreite teilen.
  Ein Kandidat: Kamera nur mit 32/16 MHz (15,8 fps) statt 48/16 MHz laufen lassen.

**WebRTC (libpeer, vendored in `webrtc-lan/components/libpeer`, Änderungen in dessen README):**
- Mit ESP-IDF 6 / mbedtls 4.1 nötig:
  - `CONFIG_MBEDTLS_SSL_DTLS_SRTP`
  - `CONFIG_MBEDTLS_X509_CREATE_C`/`_CRT_WRITE_C`
  - **`CONFIG_MBEDTLS_SSL_KEEP_PEER_CERTIFICATE=y`** (sonst meldet libpeer „no remote fingerprint“)
  - `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY` (der 100-KB-Puffer `nalu_buf` liegt im PSRAM)
  - `CONFIG_LWIP_MAX_SOCKETS=16`
  - für libsrtp (sepfy/srtp) mit GCC 15: `-Wno-error=incompatible-pointer-types`
- Das DTLS-Zertifikat ist ECDSA P-256 (`CONFIG_DTLS_USE_ECDSA=1`), ein Angebot (Offer) ist in 0,45 s fertig.
- Das RTP-H.264 nutzt FU-A, deshalb ist `packetization-mode=1` in der SDP ergänzt. Die RTP-Zeitstempel kommen aus der Uhr.
- Browser verbergen ihre Host-Adresse als `….local` (mDNS). libpeer löst sie meist auf. Klappt das nicht, kommt die
  Verbindung trotzdem zustande, aber erst nach etwa 10 s (mDNS-Timeout). Das lässt sich verbessern.
- Internes RAM während einer Sitzung: 56 KB frei, Minimum 24 KB.

**Warum die normale Firmware umgebaut werden muss:** Die vorkompilierte Konfiguration des Arduino-Cores 4.0.0
(`.../packages/esp32/tools/esp32s3-libs/4.0.0/sdkconfig`) hat `MBEDTLS_SSL_DTLS_SRTP` und `SSL_KEEP_PEER_CERTIFICATE`
abgeschaltet und nutzt kleine Caches. Mit arduino-cli lässt sich das nicht ändern. Nötig ist **Arduino als
ESP-IDF-Komponente**: ein eigenes sdkconfig, der Arduino-Code bleibt weitgehend gleich.

## Prusas WebRTC-Anfrage (aus der Probe-Firmware)

Der Branch `experiment/webrtc-probe` meldet das Feature `WebRtc` und protokolliert die Socket.IO-Ereignisse als
schemalosen Protobuf-Dump (`src/socketio/sio_probe.*`).

- Ablauf beim Öffnen der Live-Ansicht: erst `trigger` (get_features/get_status), dann das Ereignis **`webrtc`**.
- Felder des webrtc-Protobufs:
  - 1 camera_token
  - 2 request_id
  - 3 fingerprint
  - 4 Sdp
  - 5 message_type (1 = REQUEST)
  - 7 client_type (2 = CLIENT)
  - 8 IceConfiguration
  - 9 WebRtcVideoSettings
- ICE: Google-STUN plus **TURN `coturn.prusa3d.com`** (5349 TLS, 3478 UDP/TCP) mit Zugangsdaten, Policy ALL, ttl 300.
- Video-Einstellungen: quality SD **640×480, 12 fps**, plan_priority 1, ttl 300, apply_scope TURN.
- **Die Kamera muss mit dem OFFER antworten.** libpeer erzeugt ohnehin das Angebot, das passt also.
- Mit der Probe-Firmware zeigt die App einen Play-Button.
- Offene Frage: Akzeptiert die App 320×240 statt 640×480?
- Bekannte Schwächen der Probe: Die Maske „1“ verdeckt auch das Trigger-Feld get_status, und Feld 3 (fingerprint)
  sollte ebenfalls maskiert werden, falls die Probe wiederverwendet wird.
- Die genauen Feldnummern der Unter-Nachrichten stehen in `src/protobuf/prusa_cam.proto`. Die Werte haben nur die
  Probe-Logs auf dem Gerät gezeigt, gespeichert wurden sie nicht.

## Nächste Schritte (vorgeschlagen, noch nicht freigegeben)

1. **Prusa-Test als ESP-IDF-Testfirmware** (Basis `webrtc-lan`):
   - Socket.IO-Anbindung an `camera-signaling.prusa3d.com` mit Token und Fingerprint, nur lesend aus dem NVS
     (`EEPROM_ADDR_FINGERPRINT_*`, 80 B, und `EEPROM_ADDR_TOKEN_*`, 40 B, in `mcu_cfg.h`).
   - Features einschließlich WebRtc melden, auf `webrtc` REQUEST mit einem OFFER antworten (request_id übernehmen).
   - ICE-Server aus der Anfrage in libpeer übernehmen; libpeer kann TURN.
   - Prüfen: Spielt die App 320×240 ab? Läuft die Verbindung über TURN?
   - Alternative: die Socket.IO/Protobuf-Teile aus der Arduino-Firmware (`src/socketio/*`, nanopb) übernehmen.
2. **Umbau der normalen Firmware** auf „Arduino als ESP-IDF-Komponente“ (eigenes sdkconfig, große Caches), dann WebRTC
   neben MJPEG einbauen. Den Encoder nur bei aktiver Sitzung laufen lassen.
3. Kleinere Verbesserungen: Kamera 32/16 MHz, schnellerer Verbindungsaufbau, PLI/Keyframe-Anforderung auswerten,
   mehrere Zuschauer.

## Sonstiges aus der Sitzung

- **Mehrere MJPEG-Clients:** bis zu 3 gleichzeitig. Das ist fertig, in v53 enthalten und gepusht.
- **Branches:** `experiment/webrtc-probe` und `experiment/h264-test` gibt es nur lokal. Der alte Fork-Branch
  `xiao-esp32s3-ov5640-1.1.4` ist gelöscht.
- **Arbeitsweise:** Pushen nur auf ausdrückliche Bitte. Experimente auf eigenen Branches. Antworten auf Deutsch.
