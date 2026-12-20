# Übergabe: Live-Video (H.264 / WebRTC) für die XIAO-Kamera in Prusa Connect

Stand: 20.12.2026, Firmware **`1.1.4-xiao-ov5640.55`** (Release `v1.1.4-xiao-ov5640.55` auf GitHub), Branch
**`master`** auf dem Fork (`fork`, HeikoGr) = lokal `feature/webrtc`. Diese Datei ist der Einstieg für eine neue
Sitzung. Details stehen in `doc/video.md` (Live-Video), `doc/security.md`, `idf/README.md`,
`idf/components/libpeer/README.md` und `ESP32_PrusaConnectCam/CHANGELOG.md`.

## Ziel und Stand in Kürze

Die Prusa App bzw. Prusa Connect soll von der XIAO ESP32-S3 Sense + OV5640 ein Live-Bild zeigen. Die App nutzt
**WebRTC mit H.264**, signalisiert über Socket.IO (`camera-signaling.prusa3d.com`).

| Thema | Stand |
|---|---|
| Live-Video in der App, WLAN/LAN | **läuft**: 320×240, H.264 in Software, Verbindung in etwa 0,35 s |
| Live-Video über Mobilfunk | **läuft nur, wenn die App ein Relay (TURN) von Prusa bekommt**, siehe unten |
| Einbau in die normale Firmware | **fertig**: ESP-IDF-Build in `idf/` (Arduino als ESP-IDF-Komponente) |
| Arduino-Build (`fw_build.sh`) | baut weiter alle Boards, aber **ohne** WebRTC (Fotos, MJPEG) |
| Sicherheit | Audit erledigt (v55): STUN-Parser, SDP, CSRF-Sperre, Token-Maske, Hostname-Prüfung |
| Release-Binaries | **fertig**: `.github/workflows/release.yml`, erstes Release `v1.1.4-xiao-ov5640.55` mit 19 Dateien |
| Dokumentation | README ist eine kurze Startseite, die Themen liegen in `doc/*.md` (siehe unten) |

## Branches

- **Herkunft:** Die XIAO/OV5640-Variante bis `1.1.2-xiao-ov5640.44` stammt von **Sam Lovick** (Remote `origin` =
  `SamLovick/Prusa-Firmware-ESP32-Cam`, Branch `xiao-esp32s3-ov5640`, Stand 13.12.2026). Ab `.45` ist es die Arbeit
  dieses Forks. Credits stehen im README (Abschnitt „Credit and license“) und im Kopf des CHANGELOG, dazu sein
  Core-One-Gehäuse (Printables, CC BY-NC-SA, Remix von KeepTheBOX).
- **`master` auf dem Fork ist führend** und enthält alles (v55, WebRTC, Sicherheitskorrekturen).
- Der alte Branch `xiao-esp32s3-ov5640` ist gelöscht. `feature/webrtc` ist lokal und zeigt auf denselben Stand.
- `experiment/webrtc-probe` und `experiment/h264-test` gibt es nur lokal (Vorarbeiten, nicht mehr nötig).
- `experiments/h264-test` bleibt im Repo: `setup-esp_h264.sh` erzeugt dort `components/esp_h264`, das `idf/` nutzt.

## Gerät, Bauen und Einspielen

- Kamera im LAN: `192.168.178.144` (`prusa-esp32cam.local`), nicht per USB am Rechner. Status `/status`, Log `/get_logs`.
- ESP-IDF **v6.1.1** unter `~/esp/esp-idf-v6.1.1`: `. ~/esp/esp-idf-v6.1.1/export.sh`, dann in `idf/` `idf.py build`.
  Einmalig vorher `experiments/h264-test/setup-esp_h264.sh` und `idf/setup-libs.sh` (siehe `idf/README.md`).
- Arduino-Prüfbuild: `/home/develop/.cache/prusa-pr-build/arduino-cli --config-file .../arduino-cli.yaml compile -b <FQBN aus fw_build.sh>`.
- **Einspielen** (vom Nutzer erlaubt, auch während eines Drucks):
  ```
  cp idf/build/ESP32_PrusaConnectCam.bin build/XIAO_ESP32S3_v55_webrtc_web-update.bin
  S=$(stat -c %s build/XIAO_ESP32S3_v55_webrtc_web-update.bin)
  curl "http://192.168.178.144/set_firmware_size?size=$S"
  curl -F "firmware=@build/XIAO_ESP32S3_v55_webrtc_web-update.bin" http://192.168.178.144/upload
  curl http://192.168.178.144/action_reboot; sleep 40
  ```
- **Prüfen, ob die neue Firmware läuft:** Zeile 3 von `/get_logs` zeigt `ELF xxxxxxxxx`. Das Build-Datum dort kann alt sein.
  Die ELF-ID aus der .bin: Python `i = d.find(bytes.fromhex('3254cdab'))`, dann `d[i+0x90:i+0x95].hex()[:9]`.
- Ein Web-Update des Nutzers hat einmal nicht gegriffen (alte ELF lief weiter). Deshalb immer die ELF-ID prüfen.
- Die neue Firmware wird erst nach der WLAN-Verbindung als gültig markiert (`FW_VERIFY_ROLLBACK_LATER`). Ein Absturz
  davor führt zurück auf die vorige Firmware.
- **Absturz-Analyse:** Der Core Dump landet in der Partition `coredump`. Beim nächsten Start steht die Zusammenfassung
  im Log (`Crash dump: task ...`), danach wird er gelöscht. Auflösen mit
  `xtensa-esp32s3-elf-addr2line -pfiaC -e <elf> <adressen>`. **Die ELF jedes eingespielten Builds aufheben**
  (bisher in `scratchpad/elf_<id>/`; das Release legt sie als `*_elf.zip` bei).
- Während Tests: eine Hintergrundschleife fragt `/status` und `/get_logs` alle 3–4 s ab und speichert sie, so bleiben
  die Daten auch bei einem Absturz erhalten. Nach Tests die Kamera neu starten.

## Releases und Workflow

- **Neues Release:** `FW_VARIANT_VERSION` in `mcu_cfg.h` erhöhen, Eintrag `## 1.1.4-xiao-ov5640.NN — Datum` im
  CHANGELOG, committen, pushen, dann Tag `v1.1.4-xiao-ov5640.NN` setzen und pushen. Der Workflow baut und legt das
  Release an, die Notizen kommen aus dem CHANGELOG-Abschnitt der Version. Tags mit `-rc` werden Vorabversionen.
- „Run workflow“ (von Hand) baut nur, die Dateien liegen als Artefakte am Lauf.
- **Jobs:** 8 Arduino-Boards als Matrix parallel (`fw_build.sh <board-ordner>`; ohne Argument baut das Skript weiter
  alle Boards nacheinander), ESP-IDF-Build im Container `espressif/idf:v6.1.1`, danach der Release-Job.
- **Dateien:** `XIAO_ESP32S3_WebRTC_<ver>_web-update.bin`, `…_usb-flash-0x0.bin` (komplettes Abbild ab 0x0, löscht
  die Einstellungen, weil es den NVS-Bereich mit 0xFF füllt), `…_elf.zip`, dazu `.bin`/`.zip` aller Arduino-Boards.
- **Caches:** `~/.arduino15`, kompilierter Core pro Board (`~/.cache/arduino`), ccache und `managed_components` des
  ESP-IDF-Builds, `esp_h264`. Im Container-Job relative Pfade nutzen (`github.workspace` ist dort der Host-Pfad).
- **Laufzeiten:** alter Workflow knapp 13 min (Boards nacheinander 12,5 min). Neuer Workflow, erster Lauf mit leeren
  Caches: 7,5 min (Arduino-Matrix 3,5–4 min, ESP-IDF 7,4 min). Mit gefüllten Caches noch nicht gemessen.
- **Versionen (Stand 19.12.2026):** Actions checkout v7, cache v6, upload-artifact v7, download-artifact v8,
  action-gh-release v3; arduino-cli 1.6.1. Bibliotheken, Arduino-Core 4.0.0, ESP-IDF 6.1.1, esp_h264 1.5.2 und
  esp32-camera 2.2.0 sind die neuesten. Ältere Komponenten im Lock (RainMaker, esp-sr, w5500, …) gibt
  `arduino-esp32` selbst vor, die Firmware nutzt sie nicht.
- Lokal getestet: beide Builds aus einem frischen Klon, alle 8 Boards kompilieren.

## Dokumentation

| Datei | Inhalt |
|---|---|
| `README.md` | Startseite: Funktionen, welche Datei für welches Board, Schnellstart, Inhaltsverzeichnis |
| `doc/installation.md` | Release-Dateien, Web-Update, USB, Browser-Flash, Bauen (Arduino, `fw_build.sh`, ESP-IDF) |
| `doc/setup.md` | Prusa Connect, Web-Oberfläche Tab für Tab, Service-AP, Werksreset, Status-LED |
| `doc/video.md` | MJPEG-Stream, Live-Video (WebRTC), Mobilfunk, warum nur die XIAO |
| `doc/api.md` | Web-API, serielle Konsole (Anker `#serial_cfg`, darauf verweisen die Board-Anleitungen) |
| `doc/hardware.md` | Ausstattung der Boards, microSD-Karte, Schutzfolie und Kühlung, Fokus, DHT-Sensor |
| `doc/troubleshooting.md` | Logs, Crash Dump, häufige Probleme |
| `doc/security.md` | Login, CSRF-Sperre, was geschützt ist und was nicht |
| `doc/<Board>/README.md` | Board-Anleitungen von Prusa (Flashen, Pins); die XIAO-Anleitung nennt den Live-Video-Build |

Alte, schon vorher kaputte Anker in Board-Anleitungen: `#different_mcu` (ESP32-S3-CAM, XIAO), `#ext_wifi` (XIAO).

## Wie die Live-Sitzung abläuft

- Prusa schickt per Socket.IO ein `webrtc`-REQUEST (Protobuf, `src/protobuf/prusa_cam.proto`) mit ICE-Konfiguration:
  Google-STUN plus TURN `coturn.prusa3d.com` (5349 TLS, 3478 UDP/TCP). Policy ALL, plan_priority 1, ttl 300.
- Die Kamera antwortet mit dem OFFER (libpeer), danach Kandidaten. Der Sensor läuft während der Sitzung in YUV 320×240,
  Fotos, Zeitraffer und MJPEG bekommen JPEG per Software daraus.
- TURN-Zugangsdaten nach coturn-REST-Art: Nutzer `ablauf:id` (id 7 Zeichen, in jeder Anfrage gleich), Passwort
  28 Zeichen (Base64 HMAC-SHA1), 360 s gültig. **Token und TURN-Daten werden nie geloggt** (nur maskiert) und stehen
  in keinem Commit (alle 320 Commits geprüft).

## Mobilfunk: Erkenntnisse

- Ohne Relay der App kommt **kein einziges Paket** des Telefons an der Kamera an, weder IPv4 noch IPv6.
- Der IPv6-Selbsttest der Kamera (`webrtc.ipv6_test` in `/status`) ist erfolgreich: Der IPv6-Weg der Kamera funktioniert.
  Das Problem liegt beim Telefon bzw. Mobilfunknetz.
- Die App versucht es nach etwa 20–40 s erneut. Bekommt sie dann ein Relay, steht die Verbindung in rund 0,35 s.
- **Eigenes Relay der Kamera** über Prusas TURN (`WEBRTC_TURN_ENABLE`, `WEBRTC_TURN_FALLBACK`): Prusa antwortet mit
  **486 (Allocation Quota Reached)**, auch wenn die App gerade kein Relay hat. Vermutlich gilt ein Relay pro Konto. Deshalb abgeschaltet.
- Kandidaten einzeln senden (Trickle, `WEBRTC_TRICKLE_OWN_CANDIDATES`): kein Gewinn, abgeschaltet.
- Eine Portfreigabe in der Fritzbox möchte der Nutzer **nicht**.
- **Einzige robuste Lösung:** ein eigener TURN-Server mit öffentlicher Adresse (z. B. coturn auf einem VPS). Offene
  Frage an den Nutzer: Gibt es so einen Server? Die Kamera-Seite (TURN-Client in libpeer) ist vorhanden.

## Technische Erkenntnisse (für alles Weitere)

- **Kamera (OV5640, YUV422):** `sensor->set_pll(s, 0, 24, 1, 0, 1, 1, 1, 6)` ergibt SYSCLK 48 MHz / PCLK 16 MHz,
  also 23,7 fps bei 320×240. fps = SYSCLK / (2060 × 984) mit Binning.
- **Encoder (esp_h264 1.5.2 = openh264, nur vorkompiliert, nur ESP32-S3/P4):** große Caches machen ihn 2,1× schneller
  (QVGA 60 ms pro Bild, in der Firmware etwa 78 ms). Mehrere Threads und 640×480 gehen nicht, nicht weiterverfolgen.
- **libpeer** (vendored in `idf/components/libpeer`): Änderungen in dessen README. Mit ESP-IDF 6 / mbedtls 4.1 nötig:
  `MBEDTLS_SSL_DTLS_SRTP`, `MBEDTLS_X509_CREATE_C`/`CRT_WRITE_C`, `MBEDTLS_SSL_KEEP_PEER_CERTIFICATE`,
  `SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY`, `LWIP_MAX_SOCKETS=16`, `-Wno-error=incompatible-pointer-types` für libsrtp.
- **Warum nicht arduino-cli:** Die vorkompilierte sdkconfig des Arduino-Cores 4.0.0 hat DTLS-SRTP und
  KEEP_PEER_CERTIFICATE aus und kleine Caches. Deshalb der ESP-IDF-Build.
- **Socket.IO-Task:** Stack 8192. Der Trickle-Versuch lief mit 4096 über (Senden aus dem TLS-Lesen heraus), seitdem
  statische Puffer. Reserve etwa 2,7 KB.
- `dependencies.lock` in `idf/` ist committed: feste Versionen der Managed Components.

## Welche Boards können WebRTC?

**Nur die XIAO ESP32-S3 Sense.** Gründe:
- Der ESP-IDF-Build ist fest auf die XIAO eingestellt (Defines `ARDUINO_XIAO_ESP32S3`, USB-CDC, 8 MB QIO-Flash, OPI-PSRAM,
  Partitionen wie `default_8MB` mit 3,2 MB App-Slots).
- Klassische ESP32-Boards (AI Thinker, WROVER, M5 TimerCam) haben keine esp_h264-Bibliothek (nur S3/P4) und keine
  Vektorbefehle (PIE), mit denen der Encoder schnell genug ist. Dort geht es nicht.
- Andere S3-Boards (ESP32-S3-EYE, ESP32-S3-CAM, Freenove, M5 Unit CamS3) wären grundsätzlich möglich, brauchen aber je
  ein eigenes sdkconfig (Flash, PSRAM-Modus), eigene Defines, andere Kamera-Einstellungen und Tests auf echter Hardware.
  Die Arduino-Builds dieser Boards nutzen `min_spiffs` (1,9 MB App), die WebRTC-Firmware ist 2,2 MB groß, ein Wechsel
  ginge also nur einmal per USB mit neuer Partitionstabelle.

## Offene Punkte

1. Mobilfunk: eigener TURN-Server (Antwort des Nutzers steht aus).
2. Möglich: Kamera 32/16 MHz statt 48/16 MHz (weniger PSRAM-Last beim Encoder), PLI/Keyframe-Anforderung auswerten,
   mehrere Zuschauer.
3. `/saved-photo.jpg` liefert gelegentlich 404: das liegt am Aufnahme-Zeitpunkt (`GetCameraCaptureSuccess`), nicht an der CSRF-Sperre.
4. Release-Workflow: beim nächsten Tag die Laufzeit mit gefüllten Caches ansehen (vor allem ccache im ESP-IDF-Job).

## Arbeitsweise

- Antworten auf Deutsch. Pushen nur auf ausdrückliche Bitte. Experimente auf eigenen Branches.
- Testfirmwares lesen WLAN- und Prusa-Daten nur aus dem NVS, sie schreiben sie nicht.
- Private Daten des Nutzers nicht in externe Anfragen.
