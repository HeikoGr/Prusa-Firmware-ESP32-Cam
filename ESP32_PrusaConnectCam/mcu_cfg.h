/**
   @file mcu_cfg.h

   @brief Library configuration MCU

   @author Miroslav Pivovarsky
   Contact: miroslav.pivovarsky@gmail.com

   @bug: no know bug
*/

#ifndef _MCU_CFG_H_
#define _MCU_CFG_H_

/* ----------------- CAMERA TYPE  ---------------*/
#define AI_THINKER_ESP32_CAM            false
#define ESP32_WROVER_DEV                false
#define CAMERA_MODEL_ESP32_S3_DEV_CAM   false
#define CAMERA_MODEL_ESP32_S3_EYE_2_2   false
#define CAMERA_MODEL_XIAO_ESP32_S3_CAM  true
#define CAMERA_MODEL_ESP32_S3_CAM       false
#define ESP32_S3_WROOM_FREENOVE         false
#define M5STACK_TIMERCAMERA             false
#define ESP32_M5_UNIT_CAMS3             false

/* ---------------- AUTOFOCUS CFG  --------------*/
#define ENABLE_OV5640_AUTOFOCUS     true                    ///< enable OV5640 VCM autofocus support (uploads AF firmware to sensor MCU, skipped on other sensors)

/* ---------------- BASIC MCU CFG  --------------*/
/* SW_VERSION is the upstream base version obtained from GitHub. Keep it
   unchanged: it is reported to Prusa Connect and used to identify the base
   firmware. Track local modifications with FW_VARIANT_VERSION and CHANGELOG.md. */
#define SW_VERSION                  "1.1.4"                 ///< upstream base SW version (from GitHub)
#define FW_VARIANT                  "XIAO ESP32-S3 + OV2640/OV3660/OV5640" ///< hardware/feature variant name
#define FW_VARIANT_VERSION          "1.1.4-xiao-ov5640.64"  ///< variant version - bump on every change, see CHANGELOG.md
#define SW_BUILD_TIME               __DATE__ " " __TIME__   ///< build date and time. Expanded only in var.cpp, the build scripts compile var.cpp in every build
#define SW_BUILD_MAX_LEN            48                      ///< max length of SW_BUILD incl. NUL
#define SW_BUILD                    SwBuild                 ///< build: date, time and ELF SHA256, the same in all files. var.cpp, completed in setup()
extern char SwBuild[SW_BUILD_MAX_LEN];                      ///< build string, var.cpp
#define CONSOLE_VERBOSE_DEBUG       false                   ///< enable/disable verbose debug log level for console
#define CERT_DIAGNOSTIC             false                   ///< enable/disable one-time diagnostic of the TLS certificate chain
#define DEVICE_HOSTNAME             "Prusa-ESP32cam"        ///< device hostname
#define CAMERA_JPEG_BUFFER_MAX      983040                  ///< JPEG buffer of the camera driver: 0.5 B per pixel, at most this size [B]. The default of the driver is 0.2 B per pixel, bigger photos are lost
#define CAMERA_JPEG_BUFFER_MIN_PSRAM (3 * 1024 * 1024)      ///< the bigger JPEG buffer is used only with a free PSRAM block above this size [B]
#define CAMERA_MAX_FAIL_CAPTURE     5                       ///< maximum count for failed capture
#define CAMERA_INIT_ATTEMPTS        3                       ///< maximum count of the camera init with the same frame size, when the sensor does not acknowledge the register write (probe, frame size)
#define CAMERA_INIT_RETRY_DELAY     100                     ///< delay before the next camera init with the same frame size [ms]
#define TLS_PSRAM_ALLOC_MIN_SIZE    1024                    ///< mbedTLS allocations from this size (TLS buffers, certificates, handshake) are in PSRAM, smaller allocations in internal RAM [B]
#define MALLOC_INTERNAL_MAX_SIZE    1024                    ///< malloc/new up to this size in internal RAM, larger in PSRAM (Arduino default 4096). lwIP TCP segments ~1.5 KB [B]

/* ------------ PRUSA BACKEND CFG  --------------*/
#define HOST_URL_CAM_PATH           "/c/snapshot"           ///< path for sending photo to prusa connect
#define HOST_URL_INFO_PATH          "/c/info"               ///< path for sending info to prusa connect
#define REFRESH_INTERVAL_MIN        1                       ///< minimum refresh interval for sending photo to prusa connect [s]
#define REFRESH_INTERVAL_MAX        600                     ///< maximum refresh interval for sending photo to prusa connect [s]
#define HOST_RESPONSE_TIMEOUT       20000                   ///< timeout for response from prusa connect [ms]. Must be shorter than WDG_TIMEOUT
#define HOST_RESPONSE_SLOW          5000                    ///< a response slower than this is written to the log [ms]
#define TLS_HANDSHAKE_TIMEOUT       20                      ///< TLS handshake timeout [s]. Default in the core is 120 s, longer than WDG_TIMEOUT. Photo capture + handshake must be shorter than WDG_TIMEOUT
#define HOST_SOCKET_TIMEOUT         5000                    ///< TCP connect and max wait for the progress of one write to prusa connect and to OTA server (check of the new version) [ms]. Default in the core is 30000, client.setTimeout() does not change it
#define PHOTO_SEND_TIMEOUT          60000                   ///< max time for sending the photo data to prusa connect [ms]. Can be longer than WDG_TIMEOUT, every sent fragment resets the watchdog. A write without progress ends after HOST_SOCKET_TIMEOUT

/* -------------- DIGITAL ZOOM CFG --------------*/
/* Digital zoom is a software centre-crop of the captured frame (the sensor
   stays at the selected framesize). Zoom is capped per framesize so the cropped
   output never falls below the minimum size below - otherwise a high zoom on a
   small framesize would leave only a handful of pixels. */
#define ZOOM_MAX_PERCENT            400                     ///< absolute maximum digital zoom [%]
#define ZOOM_MIN_OUTPUT_WIDTH       640                     ///< zoomed crop never narrower than this [px]
#define ZOOM_MIN_OUTPUT_HEIGHT      480                     ///< zoomed crop never shorter than this [px]

/* -------------- STATUS LED CFG ----------------*/
#define STATUS_LED_ON_DURATION      100                     ///< time for blink status LED when is module in the ON state [ms]
#define STATUS_LED_WIFI_AP          400                     ///< time for blink status LED when is module in the AP mode [ms]
#define STATUS_LED_STA_CONNECTING   800                     ///< time for blink status LED when is module connecting to the WiFi network [ms]
#define STATUS_LED_STA_CONNECTED    4000                    ///< time for blink status LED when is module connected to the WiFi network [ms]
#define STATUS_LED_ERROR            100                     ///< time for blink status LED when is module in the error state [ms]

/* ------------------- TASKS --------------------*/
#define TASK_SYSTEM                 1000                    ///< system task interval [ms]
#define TASK_SDCARD                 25000                   ///< sd card task interval [ms]
#define TASK_WIFI                   28000                   ///< wifi reconnect interval. Checking when is signal lost [ms]
#define TASK_SERIAL_CFG             1000                    ///< serial cfg task interval [ms]
#define TASK_SYSTEM_TELEMETRY       30000                   ///< stream telemetry task interval [ms]
#define TASK_WIFI_WATCHDOG          20000                   ///< wifi watchdog task interval [ms]
#define TASK_PHOTO_SEND             1000                    ///< photo send task interval [ms]
#define TASK_SDCARD_FILE_REMOVE     30000                   ///< sd card file remove task interval [ms]
#define TASK_LOGGER                 25000                   ///< logger task interval for print stack free size [ms]

/* --------------- WEB SERVER CFG  --------------*/
#define WEB_SERVER_PORT             80                      ///< WEB server port 
#define SERIAL_PORT_SPEED           115200                  ///< baud rate 
#define SERIAL_USB_CDC_TX_TIMEOUT   5                       ///< console over USB CDC (ESP32-S3): TX timeout [ms], when the PC does not read data. Core default is 100 ms
#define WDG_TIMEOUT                 40000                   ///< wdg timeout [second]
#define PHOTO_FRAGMENT_SIZE         2048                    ///< photo fragmentation size [bytes]
#define LOOP_DELAY                  100                     ///< loop delay [ms]
#define WIFI_CLIENT_WAIT_CON        false                   ///< wait for connecting to WiFi network
#define WEB_CACHE_INTERVAL          86400                   ///< cache interval for browser [s] 86400s = 24h. Only icons, HTML and CSS are checked with ETag every time
#define WEB_PHOTO_COPY_TIMEOUT      2000                    ///< maximum waiting for the copy of the photo for the web server, during capture of the photo [ms]
#define WEB_APPLY_CFG_DELAY         500                     ///< apply WiFi cfg or restart MCU after the web response is sent [ms]

/* --------------- OTA UPDATE CFG  --------------*/
/* This is bespoke firmware, so checking the Prusa GitHub repo for "updates"
   (and flashing stock firmware over it) is disabled. Local "Update from File"
   still works. Set to true to restore GitHub version checks / cloud update. */
#define ENABLE_OTA_CLOUD_UPDATE     false                   ///< enable GitHub OTA version check + cloud update
#define OTA_UPDATE_API_SERVER       "api.github.com"        ///< OTA update server URL
#define OTA_RESPONSE_TIMEOUT        10000                   ///< timeout for response from OTA server [ms]
#define OTA_UPDATE_API_URL          F("/repos/prusa3d/Prusa-Firmware-ESP32-Cam/releases/latest")  ///< path to file with OTA update

/* ---------------- WEBRTC CFG  --------------*/
/* Live video in Prusa Connect / Prusa app: H.264 (software encoder esp_h264) over WebRTC (libpeer), signaling over Socket.IO.
   Only in the ESP-IDF build (idf/, defines WEBRTC_IDF_BUILD): it needs its own sdkconfig (DTLS-SRTP, larger caches).
   During a session the sensor runs in YUV 320x240, the photo, the timelapse and the MJPEG stream get JPEG from it (software) */
#if defined(WEBRTC_IDF_BUILD)
#define WEBRTC_ENABLE                 true                    ///< live video over WebRTC
#define FW_VERIFY_ROLLBACK_LATER      true                    ///< a new firmware is marked as valid only after the WiFi connection, see System_TaskMain()
#else
#define WEBRTC_ENABLE                 false
#define FW_VERIFY_ROLLBACK_LATER      false
#endif
#define WEBRTC_VIDEO_WIDTH            320                     ///< video width, the sensor runs in YUV422 with this frame size during the session
#define WEBRTC_VIDEO_HEIGHT           240                     ///< video height
#define WEBRTC_VIDEO_FRAMESIZE        FRAMESIZE_QVGA          ///< frame size of the sensor during the session
#define WEBRTC_VIDEO_FPS              12                      ///< frame rate, requested by Prusa Connect
#define WEBRTC_VIDEO_GOP              12                      ///< an IDR frame every second: a lost packet is repaired quickly
#define WEBRTC_VIDEO_BITRATE          300000                  ///< target bit rate [bit/s]
#define LIVE_VIDEO_PENDING_TIMEOUT    5000                    ///< a photo is skipped at most this long after a live video request [ms]
#define WEBRTC_TURN_ENABLE            false                   ///< own TURN relay of the camera (UDP). Prusa answers 486 (allocation quota reached): off
#define WEBRTC_STUN_SERVERS_MAX       1                       ///< STUN servers of the request used by the camera (the Google servers have one address, a missing answer costs 2 s)
#define WEBRTC_CONNECT_TIMEOUT        30000                   ///< a session without the connection is ended after this time [ms]
#define WEBRTC_SDP_MAX_LEN            8192                    ///< maximum length of the SDP (offer, answer) incl. NUL, PSRAM [B]
#define WEBRTC_CANDIDATE_MAX_LEN      600                     ///< maximum length of the trickled ICE candidate incl. NUL [B]
#define WEBRTC_TRICKLE_OWN_CANDIDATES false                   ///< experiment: the candidates of the camera also as single CANDIDATE messages after the offer. Result: Prusa accepts them, the phone sent nothing anyway: off
#define WEBRTC_TURN_FALLBACK          false                   ///< own TURN relay (UDP) only when 2 s after the start of the checks no pair works and the viewer has no relay (CANDIDATE message). Prusa answers 486 then too (one relay per account): off
#define WEBRTC_LIVE_JPEG_QUALITY      80                      ///< JPEG quality (1-100) of the photo and the stream during the session (software JPEG from YUV)
#define FW_VALID_WIFI_TIME            60000                   ///< FW_VERIFY_ROLLBACK_LATER: connected WiFi for this time = the new firmware is valid [ms]
#define FW_VALID_TIMEOUT              (10UL * 60UL * 1000UL)  ///< FW_VERIFY_ROLLBACK_LATER: not valid after this time = restart, the bootloader starts the previous firmware [ms]

/* ---------------- SOCKET.IO CFG  --------------*/
#define SOCKETIO_SERVER_HOST          "camera-signaling.prusa3d.com"  ///< Socket.IO server. For development a local server, for example "192.168.1.10"
#define SOCKETIO_SERVER_PORT          443                     ///< Socket.IO server port
#define SOCKETIO_SERVER_TLS           true                    ///< true = wss (TLS, root CA in Certificate.h), false = ws (local development server)
#define SOCKETIO_SERVER_URL           "/socket.io/?EIO=4"     ///< Socket.IO v4 (Engine.IO v4), websocket without long-polling
#define SOCKETIO_LOOP_DELAY           10                      ///< loop interval of the task SocketIo [ms]
#define SOCKETIO_CHECK_INTERVAL       1000                    ///< interval for checking of WiFi, token and timeouts [ms]
#define SOCKETIO_RECONNECT_MIN        30000                   ///< minimum random interval for the next connection [ms]
#define SOCKETIO_RECONNECT_MAX        90000                   ///< maximum random interval for the next connection [ms]
#define SOCKETIO_AUTH_ACK_TIMEOUT     10000                   ///< timeout for the acknowledgment of the authentication [ms]
#define SOCKETIO_AUTH_FAIL_RETRY      300000                  ///< next connection after the failed authentication [ms]
#define SOCKETIO_REAUTH_INTERVAL      (12UL * 60UL * 60UL * 1000UL)  ///< periodic authentication, 12 hours [ms]
#define SOCKETIO_ENCODE_BUFFER_SIZE   4096                    ///< buffer for the encoded protobuf message, in PSRAM [B]. The WebRTC offer (SDP) is about 1 KB
#define SOCKETIO_LOG_DATA_MAX_LEN     256                     ///< maximum data of the received message in the log (hex text 3 B for each byte, buffer in PSRAM) [B]
#define SOCKETIO_REQUEST_ID_MAX_LEN   64                      ///< maximum length of the request ID from the server incl. NUL [B]
#define SOCKETIO_CONFIG_STRING_MAX_LEN 64                     ///< buffer for the camera name from the server incl. NUL, longer name = decoding error. Printing job name only for the log, longer is truncated [B]
#define SOCKETIO_FLASH_TIME_MIN       50                      ///< minimum flash duration from the server, the same as on the web page [ms]
#define SOCKETIO_FLASH_TIME_MAX       1500                    ///< maximum flash duration from the server, the same as on the web page [ms]
#define SOCKETIO_PHOTO_QUALITY_BEST   10                      ///< JPEG quality for the photo quality 100 % from the server, the best quality on the web page
#define SOCKETIO_PHOTO_QUALITY_WORST  63                      ///< JPEG quality for the photo quality 1 % from the server, the worst quality on the web page
#define SOCKETIO_WS_PING_INTERVAL     60000                   ///< websocket heartbeat: ping interval [ms]
#define SOCKETIO_WS_PONG_TIMEOUT      90000                   ///< websocket heartbeat: pong timeout [ms]
#define SOCKETIO_WS_DISCONNECT_COUNT  5                       ///< websocket heartbeat: disconnect after this count of missed pongs

/* ---------- RESET CFG CONFIGURATION  ----------*/
#define CFG_RESET_TIME_WAIT         10000                   ///< wait to 10 000 ms = 10s for reset cfg during grounded CFG_RESET_PIN 
#define CFG_RESET_LOOP_DELAY        100                     ///< delay in the loop for reset cfg
#define CFG_RESET_REQUEST_MAGIC     0x52455346              ///< reset cfg requested from the serial console, value in the RTC memory kept during the software restart

/* ------------- LOG ROUTING / BUFFERS ----------*/
/* "Routine" messages are the high-frequency operational logs (photo capture,
   upload cycle, telemetry). They can be switched off at runtime so the boot /
   error messages are easy to read. Default state after boot: */
#define LOG_ROUTINE_MESSAGES_DEFAULT  false                 ///< true = show routine messages after boot, false = suppress
#define LOG_BOOT_BUFFER_MAX           6000                  ///< max bytes kept in the in-RAM boot log
#define LOG_ERROR_BUFFER_MAX          4000                  ///< max bytes kept in the in-RAM error/warning log (ring)

/* --------------- MicroSD INIT -----------------*/
/* SDMMC clock in kHz. The XIAO ESP32-S3 Sense SD slot is often unreliable at
   the 20 MHz default; the code first tries SD_INIT_FREQ_KHZ, then retries at
   the lower SD_INIT_FREQ_FALLBACK_KHZ. Frequencies: 40000=40MHz, 20000=20MHz,
   400=probing/low. */
#define SD_INIT_RETRY_COUNT         10                      ///< number of SD mount attempts
#define SD_INIT_SETTLE_MS           800                     ///< delay before the first mount, lets the card power up
#define SD_INIT_RETRY_DELAY_MS      350                     ///< delay between mount attempts
#define SD_INIT_HIGHFREQ_ATTEMPTS   3                       ///< first N attempts use SD_INIT_FREQ_KHZ, rest use fallback
#define SD_INIT_FREQ_KHZ            10000                   ///< first-attempts SDMMC clock [kHz] (lowered from 20 MHz for write reliability on the XIAO Sense SD-over-FPC wiring)
#define SD_INIT_FREQ_FALLBACK_KHZ   400                     ///< retry SDMMC clock [kHz] (slow but reliable)
#define SD_INIT_FORMAT_IF_FAILED    false                   ///< DESTRUCTIVE: format card to FAT32 if mount fails

/* ---------------- MicroSD Logs ----------------*/
#define LOGS_FILE_PREFIX            "SysLog_"               ///< syslog file name prefix, file name is prefix + NNNN + suffix
#define LOGS_FILE_SUFFIX            ".log"                  ///< syslog file name suffix
#define LOGS_FILE_PATH              "/"                     ///< directory for log files
#define LOGS_FILE_MAX_SIZE          1024                    ///< maximum file size in the [kb]
#define LOGS_FILE_MAX_COUNT         100                     ///< maximum count of the log files on the micro SD card
#define FILE_REMOVE_MAX_COUNT       5                       ///< maximum count for remove files from sd card
#define LOGS_QUEUE_SIZE             32768                   ///< size of the queue for log messages, in PSRAM [B]
#define LOGS_MSG_MAX_LEN            4096                    ///< maximum length of the log message, longer message is cut [B]
#define LOGS_FLUSH_TIMEOUT          500                     ///< maximum waiting for log message and fsync interval [ms]
#define LOGS_CARD_RETRY             10000                   ///< interval for mount the micro SD card again, when the card was removed [ms]
#define LOGS_RESTART_FLUSH_TIMEOUT  2000                    ///< maximum waiting for write the log messages before MCU restart [ms]
static_assert((LOGS_MSG_MAX_LEN + 16) <= (LOGS_QUEUE_SIZE / 2), "LOGS_MSG_MAX_LEN is too big for LOGS_QUEUE_SIZE");

/* ---------------- AP MODE CFG  ----------------*/
#define STA_AP_MODE_TIMEOUT         300000                  ///< how long is AP enable after start, when is module in the STA mode [ms]
#define SERVICE_WIFI_SSID_UID       false                   ///< enable/disable added UID to service SSID name
#define SERVICE_WIFI_SSID           F("ESP32_camera")       ///< service WI-FI SSID name. Maximum length SERVICE_WIFI_SSID + UID = 32
#define SERVICE_WIFI_PASS           F("12345678")           ///< service WI-FI password
#define SERVICE_WIFI_CHANNEL        10                      ///< service WI-FI channel
#define SERVICE_LOCAL_IP            F("192.168.0.1")        ///< service WI-FI module IP address
#define SERVICE_LOCAL_GATEWAY       F("192.168.0.1")        ///< service WI-FI module gateway
#define SERVICE_LOCAL_MASK          F("255.255.255.0")      ///< service WI-FI module mask
#define SERVICE_LOCAL_DNS           F("192.168.0.1")        ///< service WI-FI module DNS

/* ----------------- IPv4 CFG -------------------*/
#define IPV4_ADDR_MAX_LENGTH        15                      ///< maximum length for IPv4 address

/* ----------------- WiFi CFG -------------------*/
#define WIFI_STA_WDG_TIMEOUT        60000                   ///< STA watchdog timeout [ms]
#define WIFI_STA_FAST_RETRY_COUNT   3                       ///< failed STA connections (network not found, rejected by the AP) with the immediate retry of the core, then every TASK_WIFI
#define WIFI_POWER_SAVE             true                    ///< WiFi modem sleep when nobody uses the web page. Less heat, the first request after a break takes a bit longer
#define WIFI_POWER_SAVE_DELAY       30000                   ///< time from the last request of the web page to the WiFi modem sleep [ms]
#define WIFI_DISABLE_UNENCRYPTED_STA_PASS_CHECK false       ///< enable/disable WEP/WPA/WPA2/... encryption for STA mode . for the wifi network without encryption set to false

/* --------- FORCED STA CREDENTIALS (optional) ---------
   Off by default: WiFi is set up through the service AP and stored in EEPROM,
   so the binary holds no credentials. When enabled, the module always boots straight into WiFi client (STA)
   mode and connects to the network below using DHCP - it never starts the
   configuration Access Point. The credentials are written to EEPROM on the
   first boot (or whenever they differ), so the STA gating logic that reads
   EEPROM stays consistent. Set WIFI_FORCE_STA_CREDENTIALS to false to
   restore the normal AP-based provisioning behaviour. */
#define WIFI_FORCE_STA_CREDENTIALS  false                   ///< force STA connection to the network below, disable service AP
#define WIFI_FORCE_STA_SSID         F("YOUR_WIFI_SSID")     ///< WiFi SSID, only used when WIFI_FORCE_STA_CREDENTIALS is true
#define WIFI_FORCE_STA_PASS         F("YOUR_WIFI_PASSWORD") ///< WiFi password, only used when WIFI_FORCE_STA_CREDENTIALS is true

/* ----------------- NTP CFG --------------------*/
#define NTP_SERVER_1                "pool.ntp.org"          ///< NTP server
#define NTP_SERVER_2                "time.nist.gov"         ///< NTP server
#define NTP_TIMEZONE                "CET-1CEST,M3.5.0,M10.5.0/3" ///< POSIX time zone of the file names, EXIF and log, daylight saving is automatic. Default Central Europe, "UTC0" = UTC, "GMT0BST,M3.5.0/1,M10.5.0" = London, "EST5EDT,M3.2.0,M11.1.0" = New York

/* ------------------ EXIF CFG ------------------*/
#define CAMERA_MAKE                 "OmniVision"            ///< Camera make string
#define CAMERA_MODEL                "OV2640"                ///< Camera model string
#define CAMERA_NAME_MAX_LEN         16                      ///< max length of the camera make and model string in EXIF incl. NUL. Set from the detected sensor
#define CAMERA_SOFTWARE             "Prusa ESP32-cam"       ///< Camera software string
#define FRAME_SIZE_VALUE_MAX        10                      ///< highest frame size value from the web (Camera::TransformFrameSizeDataType()). 0 - 8 same as upstream, 9 - 2048x1536, 10 - 2560x1920
#define STREAM_FRAME_SIZE_PHOTO     255                     ///< frame size of the stream: same as the photo
#define STREAM_PHOTO_SETTLE_TIME    600                     ///< photo during the stream with another resolution: time for the exposure after the change of the resolution [ms]
#define STREAM_MAX_CLIENTS          3                       ///< maximum count of the stream clients at the same time. They share the frames, the WiFi limits the frame rate
#define CAMERA_EXIF_ROTATION_STREAM false                   ///< enable camera exif rotation for stream
#define CAMERA_ROTATE_180_IN_SENSOR true                    ///< do "Image rotation 180 deg" with sensor mirror+flip (stream + AVI right way up), not EXIF

/* ---------------- TIMELAPS CFG ----------------*/
#define TIMELAPS_PHOTO_FOLDER       "/timelapse"            ///< folder for timelaps photos
#define TIMELAPS_PHOTO_PREFIX       "photo"                 ///< photo name for timelaps
#define TIMELAPS_PHOTO_SUFFIX       ".jpg"                  ///< photo file type for timelaps

/* ------------- TIMELAPSE VIDEO CFG ------------*/
/* On-device MJPEG-AVI timelapse recording, saved to the timelapse folder and
   downloadable from the web UI ("SD card photos" list). Recording is started/
   stopped manually; one frame is added per photo trigger, played back at
   TIMELAPS_VIDEO_FPS (so a slow trigger interval becomes a fast timelapse). */
#define ENABLE_TIMELAPSE_VIDEO      true                    ///< enable MJPEG-AVI timelapse recording
#define TIMELAPS_VIDEO_PREFIX       "tl_"                   ///< timelapse video file-name prefix
#define TIMELAPS_VIDEO_SUFFIX       ".avi"                  ///< timelapse video file type
#define TIMELAPS_VIDEO_FPS          10                      ///< timelapse video playback frames per second
/* Automatic deletion of the oldest videos (switch in the tab Timelapse). The limits are smaller on small cards: at most 1/16 and 1/8 of the card */
#define TIMELAPS_CLEAN_START_MB     512                     ///< delete the oldest videos when less space is free [MB]
#define TIMELAPS_CLEAN_STOP_MB      1024                    ///< delete until this space is free [MB]
#define TIMELAPS_CLEAN_MAX_FILES    10                      ///< maximum count of deleted videos in one check (every TASK_SDCARD)

/* --------------- PRUSALINK CFG ----------------*/
/* Poll the printer's local PrusaLink API (v1) for print state, to auto
   start/stop the timelapse video. Works on Prusa Core One / Buddy-firmware
   printers. Get the API key on the printer: Settings -> Network -> PrusaLink.
   The camera and printer must be on the same network. */
#define ENABLE_PRUSALINK            true                    ///< enable PrusaLink print-state polling
#define PRUSALINK_DEFAULT_IP        F("192.168.1.100")      ///< default printer LAN IP (set yours here or edit in the web UI)
#define PRUSALINK_POLL_INTERVAL_S   10                      ///< poll interval [s]
#define PRUSALINK_HTTP_TIMEOUT_MS   4000                    ///< HTTP request timeout [ms]
#define PRUSALINK_THUMB_MAX_SIZE    (256 * 1024)            ///< maximum size of the preview image of the print, in PSRAM [B]
#define PRUSALINK_THUMB_TIMEOUT_MS  15000                   ///< maximum time for the download of the preview image [ms]
#define PRUSALINK_JOB_ATTEMPTS      20                      ///< attempts to read the file name and the preview image of one print
#define PRUSALINK_AUTO_TIMELAPSE    true                    ///< default state of auto start/stop timelapse on print
#define PRUSALINK_TIMELAPSE_WAIT    true                    ///< the auto timelapse starts when the printing really starts (print_start.h). false = with the job (homing, levelling, heating)
#define ENABLE_AUTOFOCUS_ON_PRINT   true                    ///< focus the camera when the printing really starts (OV5640 with autofocus)
#define PRINT_START_MIN_LEVEL_TEMP  150                     ///< printing starts with a nozzle target above all earlier ones of the job, the earlier one must be at least this [C]
#define PRINT_START_MIN_NOZZLE_TEMP 190                     ///< without this step of the target: a nozzle target from here up counts as printing [C]
#define PRINT_START_IGNORE_MS       (15 * 1000UL)           ///< the nozzle target is ignored this long after the start of the job, it can be from the preheating [ms]
#define PRINT_START_FOCUS_DELAY_MS  (30 * 1000UL)           ///< focus this long after the nozzle reached the printing temperature [ms]
#define PRINT_START_RECORD_DELAY_MS (50 * 1000UL)           ///< recording starts after this time, later than the focus: the first frame is sharp [ms]
#define PRINT_START_NO_STEP_MS      (5 * 60 * 1000UL)       ///< additional time with a hot nozzle, when there was no step of the target [ms]
#define PRINT_START_MAX_WAIT_MS     (30 * 60 * 1000UL)      ///< focus and record at the latest this long after the start of the job [ms]

/* ---------------- FACTORY CFG  ----------------*/
#define FACTORY_CFG_PHOTO_REFRESH_INTERVAL    30                ///< in the second
#define FACTORY_CFG_PHOTO_QUALITY             10                ///< 10-63, lower is better
#define FACTORY_CFG_FRAME_SIZE                0                 ///< 0 - FRAMESIZE_QVGA, ..., 6 - FRAMESIZE_UXGA. Look function Cfg_TransformFrameSizeDataType
#define FACTORY_CFG_BRIGHTNESS                0                 ///< from -2 to 2
#define FACTORY_CFG_CONTRAST                  0                 ///< from -2 to 2
#define FACTORY_CFG_SATURATION                0                 ///< from -2 to 2
#define FACTORY_CFG_H_MIRROR                  0                 ///< Horizontal mirror. 0 - false, 1 - true
#define FACTORY_CFG_V_FLIP                    0                 ///< Vertical flip. 0 - false, 1 - true
#define FACTORY_CFG_LENS_CORRECT              1                 ///< 0 - false, 1 - true
#define FACTORY_CFG_EXPOSURE_CTRL             1                 ///< 0 - false, 1 - true
#define FACTORY_CFG_AWB                       1                 ///< automatic white balancing 0 - false, 1 - true
#define FACTORY_CFG_AWB_GAIN                  1                 ///< automatic white balancing gain 0 - false, 1 - true
#define FACTORY_CFG_AWB_MODE                  0                 ///< automatic white balancing mode (0 - Auto, 1 - Sunny, 2 - Cloudy, 3 - Office, 4 - Home)
#define FACTORY_CFG_BPC                       1                 ///< bad pixel detection
#define FACTORY_CFG_WPC                       1                 ///< white pixel correction
#define FACTORY_CFG_RAW_GAMA                  1                 ///< raw gama
#define FACTORY_CFG_WEB_AUTH_USERNAME         F("admin")        ///< user name for login to WEB interface. definition WEB_ENABLE_BASIC_AUTH must be true
#define FACTORY_CFG_WEB_AUTH_PASSWORD         F("admin")        ///< password for login to WEB interface. definition WEB_ENABLE_BASIC_AUTH must be true
#define FACTORY_CFG_WEB_AUTH_ENABLE           false             ///< enable web auth for login to WEB interface. definition WEB_ENABLE_BASIC_AUTH must be 
#define FACTORY_CFG_CAMERA_FLASH_ENABLE       false             ///< enable camera flash functionality
#define FACTORY_CFG_CAMERA_FLASH_TIME         200               ///< time for camera flash duration time [ms]
#define FACTORY_CFG_MDNS_RECORD_HOST          F("prusa-esp32cam") ///< mdns record http://MDNS_RECORD_HOST.local
#define FACTORY_CFG_AEC2                      0                 ///< enable automatic exposition
#define FACTORY_CFG_AE_LEVEL                  0                 ///< automatic exposition level
#define FACTORY_CFG_AEC_VALUE                 300               ///< automatic exposition time
#define FACTORY_CFG_GAIN_CTRL                 1                 ///< enable automatic gain
#define FACTORY_CFG_AGC_GAIN                  0                 ///< automatic gain controll gain
#define FACTORY_CFG_HOSTNAME                  F("connect.prusa3d.com")  ///< hostname for Prusa Connect
#define FACTORY_CFG_ENABLE_SERVICE_AP         1                 ///< enable service AP mode (0 = boot straight to STA/DHCP)
#define FACTORY_CFG_NETWORK_IP_METHOD         0                 ///< 0 - DHCP, 1 - Static IP
#define FACTORY_CFG_NETWORK_STATIC_IP         F("255.255.255.255") ///< Static IP address
#define FACTORY_CFG_NETWORK_STATIC_MASK       F("255.255.255.255") ///< Static Mask
#define FACTORY_CFG_NETWORK_STATIC_GATEWAY    F("255.255.255.255") ///< Static Gateway
#define FACTORY_CFG_NETWORK_STATIC_DNS        F("255.255.255.255") ///< Static DNS
#define FACTORY_CFG_IMAGE_EXIF_ROTATION       1                 ///< Image rotation 1 - 0°, 6 - 90°, 3 - 180°, 8 - 270°
#define FACTORY_CFG_TIMELAPS_ENABLE           0                 ///< enable timelaps functionality
#define FACTORY_CFG_TIMELAPS_CLEAN            1                 ///< delete the oldest timelapse videos when the microSD card is almost full
#define FACTORY_CFG_ENABLE_EXT_SENSOR         0                 ///< enable DHT22 sensor
#define FACTORY_CFG_EXT_SENSOR_UNIT           0                 ///< 0 = celsius, 1 = fahrenheit
#define FACTORY_CFG_WIFI_EAP_ENABLE           0                 ///< enable WiFi Enterprise (PEAP), 1 = enabled
#define FACTORY_CFG_WIFI_EAP_IDENTITY         F("")             ///< WiFi Enterprise anonymous identity
#define FACTORY_CFG_WIFI_EAP_USERNAME         F("")             ///< WiFi Enterprise username
#define FACTORY_CFG_WIFI_EAP_PASSWORD         F("")             ///< WiFi Enterprise password

/* ---------------- CFG FLAGS  ------------------*/
#define CFG_WIFI_SETTINGS_SAVED               0x0A              ///< flag saved config
#define CFG_WIFI_SETTINGS_NOT_SAVED           0xFF              ///< flag notsaved config
#define CFG_FIRST_MCU_START_ACK               0xFF              ///< flag first MCU start ACK -> yes, it's first mcu start
#define CFG_FIRST_MCU_START_NAK               0x0F              ///< flag first MCU start NAK -> no, it's not first MCU start
#define SECOND_TO_MILISECOND                  1000              ///< constant for convert ms to second

/* ---------------- EEPROM CFG ------------------*/
#define EEPROM_ADDR_REFRESH_INTERVAL_START        0   ///< whre is stored first byte from refresh data. 1 byte refresh interval up to FW 1.1.3, from FW 1.1.4 read only once after the FW update (EEPROM_ADDR_REFRESH_INTERVAL_U16_START)
#define EEPROM_ADDR_REFRESH_INTERVAL_LENGTH       1   ///< how long is the refresh data variable stored in the eeprom [bytes]

#define EEPROM_ADDR_FINGERPRINT_START             (EEPROM_ADDR_REFRESH_INTERVAL_START + EEPROM_ADDR_REFRESH_INTERVAL_LENGTH)    ///< where is stored first byte from refresh interval
#define EEPROM_ADDR_FINGERPRINT_LENGTH            80                                                                            ///< how long is refresh interval [bytes]

#define EEPROM_ADDR_TOKEN_START                   (EEPROM_ADDR_FINGERPRINT_START + EEPROM_ADDR_FINGERPRINT_LENGTH)              ///< where is stored first byte from fingerprint
#define EEPROM_ADDR_TOKEN_LENGTH                  40                                                                            ///< how long is fingerprint [bytes]

#define EEPROM_ADDR_FRAMESIZE_START               (EEPROM_ADDR_TOKEN_START + EEPROM_ADDR_TOKEN_LENGTH)                          ///< where is stored token
#define EEPROM_ADDR_FRAMESIZE_LENGTH              1                                                                             ///< how long is token 

#define EEPROM_ADDR_BRIGHTNESS_START              (EEPROM_ADDR_FRAMESIZE_START + EEPROM_ADDR_FRAMESIZE_LENGTH)                  ///< where is stored framesize
#define EEPROM_ADDR_BRIGHTNESS_LENGTH             1                                                                             ///< how long is framesize

#define EEPROM_ADDR_CONTRAST_START                (EEPROM_ADDR_BRIGHTNESS_START + EEPROM_ADDR_BRIGHTNESS_LENGTH)                ///< where is stored brightness
#define EEPROM_ADDR_CONTRAST_LENGTH               1                                                                             ///< how long is brightness

#define EEPROM_ADDR_SATURATION_START              (EEPROM_ADDR_CONTRAST_START + EEPROM_ADDR_CONTRAST_LENGTH)                    ///< where is stored contrast
#define EEPROM_ADDR_SATURATION_LENGTH             1                                                                             ///< how long is contrast

#define EEPROM_ADDR_HMIRROR_START                 (EEPROM_ADDR_SATURATION_START + EEPROM_ADDR_SATURATION_LENGTH)                ///< where is stored saturation
#define EEPROM_ADDR_HMIRROR_LENGTH                1                                                                             ///< how long is saturation

#define EEPROM_ADDR_VFLIP_START                   (EEPROM_ADDR_HMIRROR_START + EEPROM_ADDR_HMIRROR_LENGTH)                      ///< where is stored hmirror
#define EEPROM_ADDR_VFLIP_LENGTH                  1                                                                             ///< how long is hmirror

#define EEPROM_ADDR_LENSC_START                   (EEPROM_ADDR_VFLIP_START + EEPROM_ADDR_VFLIP_LENGTH)                          ///< where is stored vflip
#define EEPROM_ADDR_LENSC_LENGTH                  1                                                                             ///< how long is vflip

#define EEPROM_ADDR_EXPOSURE_CTRL_START           (EEPROM_ADDR_LENSC_START + EEPROM_ADDR_LENSC_LENGTH)                          ///< where is stored lens correction
#define EEPROM_ADDR_EXPOSURE_CTRL_LENGTH          1                                                                             ///< how long is lens correction

#define EEPROM_ADDR_PHOTO_QUALITY_START           (EEPROM_ADDR_EXPOSURE_CTRL_START + EEPROM_ADDR_EXPOSURE_CTRL_LENGTH)          ///< where is stored exposure ctrl
#define EEPROM_ADDR_PHOTO_QUALITY_LENGTH          1                                                                             ///< how long is exposure ctrl

#define EEPROM_ADDR_WIFI_SSID_START               (EEPROM_ADDR_PHOTO_QUALITY_START + EEPROM_ADDR_PHOTO_QUALITY_LENGTH)          ///< where is stored wi-fi ssid
#define EEPROM_ADDR_WIFI_SSID_LENGTH              33                                                                            ///< maximum length for IEEE 802.11 is 32 + 1 for save ssid length

#define EEPROM_ADDR_WIFI_PASSWORD_START           (EEPROM_ADDR_WIFI_SSID_START + EEPROM_ADDR_WIFI_SSID_LENGTH)                  ///< where is stored wifi password 
#define EEPROM_ADDR_WIFI_PASSWORD_LENGTH          64                                                                            ///< maximum length for IEEE 802.11 is 63 + 1 for save password length

#define EEPROM_ADDR_WIFI_ACTIVE_FLAG_START        (EEPROM_ADDR_WIFI_PASSWORD_START + EEPROM_ADDR_WIFI_PASSWORD_LENGTH)          ///< where is stored information about stored cfg
#define EEPROM_ADDR_WIFI_ACTIVE_FLAG_LENGTH       1                                                                             ///< maximum lenght for cfg flag

#define EEPROM_ADDR_BASIC_AUTH_USERNAME_START     (EEPROM_ADDR_WIFI_ACTIVE_FLAG_START + EEPROM_ADDR_WIFI_ACTIVE_FLAG_LENGTH)    ///< where is stored username for login with basic auth. 
#define EEPROM_ADDR_BASIC_AUTH_USERNAME_LENGTH    11                                                                            ///< maximum length for username is 10 byte + 1 byte for save length

#define EEPROM_ADDR_BASIC_AUTH_PASSWORD_START     (EEPROM_ADDR_BASIC_AUTH_USERNAME_START + EEPROM_ADDR_BASIC_AUTH_USERNAME_LENGTH)        ///< where is stored password for login with basic auth
#define EEPROM_ADDR_BASIC_AUTH_PASSWORD_LENGTH    21                                                                                      ///< maximum length for password is 20 byte + 1 byte for save length

#define EEPROM_ADDR_BASIC_AUTH_ENABLE_FLAG_START  (EEPROM_ADDR_BASIC_AUTH_PASSWORD_START + EEPROM_ADDR_BASIC_AUTH_PASSWORD_LENGTH)        ///< where is stored flag for enable/disable basic auth from user
#define EEPROM_ADDR_BASIC_AUTH_ENABLE_FLAG_LENGTH 1                                                                                       ///< how long is flag

#define EEPROM_ADDR_FIRST_MCU_START_FLAG_START    (EEPROM_ADDR_BASIC_AUTH_ENABLE_FLAG_START + EEPROM_ADDR_BASIC_AUTH_ENABLE_FLAG_LENGTH)  ///< where is stored flag for first MCU start check
#define EEPROM_ADDR_FIRST_MCU_START_FLAG_LENGTH   1                                                                                       ///< how long is flag

#define EEPROM_ADDR_CAMERA_FLASH_ENABLE_START     (EEPROM_ADDR_FIRST_MCU_START_FLAG_START + EEPROM_ADDR_FIRST_MCU_START_FLAG_LENGTH)      ///< where is stored flag for enable/disable camera flash
#define EEPROM_ADDR_CAMERA_FLASH_ENABLE_LENGTH    1                                                                                       ///< how long is flag

#define EEPROM_ADDR_CAMERA_FLASH_TIME_START       (EEPROM_ADDR_CAMERA_FLASH_ENABLE_START + EEPROM_ADDR_CAMERA_FLASH_ENABLE_LENGTH)        ///< where is stored value camera flash during time
#define EEPROM_ADDR_CAMERA_FLASH_TIME_LENGTH      2                                                                                       ///< how long is the value

#define EEPROM_ADDR_MDNS_RECORD_START             (EEPROM_ADDR_CAMERA_FLASH_TIME_START + EEPROM_ADDR_CAMERA_FLASH_TIME_LENGTH)
#define EEPROM_ADDR_MDNS_RECORD_LENGTH            41

#define EEPROM_ADDR_AWB_ENABLE_START              (EEPROM_ADDR_MDNS_RECORD_START + EEPROM_ADDR_MDNS_RECORD_LENGTH)
#define EEPROM_ADDR_AWB_ENABLE_LENGTH             1

#define EEPROM_ADDR_AWB_GAIN_ENABLE_START         (EEPROM_ADDR_AWB_ENABLE_START + EEPROM_ADDR_AWB_ENABLE_LENGTH)
#define EEPROM_ADDR_AWB_GAIN_ENABLE_LENGTH        1

#define EEPROM_ADDR_AWB_MODE_ENABLE_START         (EEPROM_ADDR_AWB_GAIN_ENABLE_START + EEPROM_ADDR_AWB_GAIN_ENABLE_LENGTH)
#define EEPROM_ADDR_AWB_MODE_ENABLE_LENGTH        1

#define EEPROM_ADDR_BPC_ENABLE_START              (EEPROM_ADDR_AWB_MODE_ENABLE_START + EEPROM_ADDR_AWB_MODE_ENABLE_LENGTH)
#define EEPROM_ADDR_BPC_ENABLE_LENGTH             1

#define EEPROM_ADDR_WPC_ENABLE_START              (EEPROM_ADDR_BPC_ENABLE_START + EEPROM_ADDR_BPC_ENABLE_LENGTH)
#define EEPROM_ADDR_WPC_ENABLE_LENGTH             1

#define EEPROM_ADDR_RAW_GAMA_ENABLE_START         (EEPROM_ADDR_WPC_ENABLE_START + EEPROM_ADDR_WPC_ENABLE_LENGTH)
#define EEPROM_ADDR_RAW_GAMA_ENABLE_LENGTH        1

#define EEPROM_ADDR_AEC2_START                    (EEPROM_ADDR_RAW_GAMA_ENABLE_START + EEPROM_ADDR_RAW_GAMA_ENABLE_LENGTH)
#define EEPROM_ADDR_AEC2_LENGTH                   1

#define EEPROM_ADDR_AE_LEVEL_START                (EEPROM_ADDR_AEC2_START + EEPROM_ADDR_AEC2_LENGTH)
#define EEPROM_ADDR_AE_LEVEL_LENGTH               1

#define EEPROM_ADDR_AEC_VALUE_START               (EEPROM_ADDR_AE_LEVEL_START + EEPROM_ADDR_AE_LEVEL_LENGTH)   
#define EEPROM_ADDR_AEC_VALUE_LENGTH              2

#define EEPROM_ADDR_GAIN_CTRL_START               (EEPROM_ADDR_AEC_VALUE_START + EEPROM_ADDR_AEC_VALUE_LENGTH)
#define EEPROM_ADDR_GAIN_CTRL_LENGTH              1

#define EEPROM_ADDR_AGC_GAIN_START                (EEPROM_ADDR_GAIN_CTRL_START + EEPROM_ADDR_GAIN_CTRL_LENGTH)
#define EEPROM_ADDR_AGC_GAIN_LENGTH               1

#define EEPROM_ADDR_LOG_LEVEL                     (EEPROM_ADDR_AGC_GAIN_START + EEPROM_ADDR_AGC_GAIN_LENGTH)
#define EEPROM_ADDR_LOG_LEVEL_LENGTH              1

#define EEPROM_ADDR_HOSTNAME_START                (EEPROM_ADDR_LOG_LEVEL + EEPROM_ADDR_LOG_LEVEL_LENGTH)
#define EEPROM_ADDR_HOSTNAME_LENGTH               51

#define EEPROM_ADDR_SERVICE_AP_ENABLE_START       (EEPROM_ADDR_HOSTNAME_START + EEPROM_ADDR_HOSTNAME_LENGTH)
#define EEPROM_ADDR_SERVICE_AP_ENABLE_LENGTH      1

#define EEPROM_ADDR_NETWORK_IP_METHOD_START       (EEPROM_ADDR_SERVICE_AP_ENABLE_START + EEPROM_ADDR_SERVICE_AP_ENABLE_LENGTH)
#define EEPROM_ADDR_NETWORK_IP_METHOD_LENGTH      1

#define EEPROM_ADDR_NETWORK_STATIC_IP_START       (EEPROM_ADDR_NETWORK_IP_METHOD_START + EEPROM_ADDR_NETWORK_IP_METHOD_LENGTH)
#define EEPROM_ADDR_NETWORK_STATIC_IP_LENGTH      4

#define EEPROM_ADDR_NETWORK_STATIC_MASK_START     (EEPROM_ADDR_NETWORK_STATIC_IP_START + EEPROM_ADDR_NETWORK_STATIC_IP_LENGTH)
#define EEPROM_ADDR_NETWORK_STATIC_MASK_LENGTH    4

#define EEPROM_ADDR_NETWORK_STATIC_GATEWAY_START  (EEPROM_ADDR_NETWORK_STATIC_MASK_START + EEPROM_ADDR_NETWORK_STATIC_MASK_LENGTH)
#define EEPROM_ADDR_NETWORK_STATIC_GATEWAY_LENGTH 4

#define EEPROM_ADDR_NETWORK_STATIC_DNS_START      (EEPROM_ADDR_NETWORK_STATIC_GATEWAY_START + EEPROM_ADDR_NETWORK_STATIC_GATEWAY_LENGTH)
#define EEPROM_ADDR_NETWORK_STATIC_DNS_LENGTH     4

#define EEPROM_ADDR_IMAGE_ROTATION_START          (EEPROM_ADDR_NETWORK_STATIC_DNS_START + EEPROM_ADDR_NETWORK_STATIC_DNS_LENGTH)
#define EEPROM_ADDR_IMAGE_ROTATION_LENGTH         1

#define EEPROM_ADDR_TIMELAPS_ENABLE_START         (EEPROM_ADDR_IMAGE_ROTATION_START + EEPROM_ADDR_IMAGE_ROTATION_LENGTH)
#define EEPROM_ADDR_TIMELAPS_ENABLE_LENGTH        1

#define EEPROM_ADDR_EXT_SENS_ENABLE_START         (EEPROM_ADDR_TIMELAPS_ENABLE_START + EEPROM_ADDR_TIMELAPS_ENABLE_LENGTH)
#define EEPROM_ADDR_EXT_SENS_ENABLE_LENGTH        1

#define EEPROM_ADDR_EXT_SENS_UNIT_START           (EEPROM_ADDR_EXT_SENS_ENABLE_START + EEPROM_ADDR_EXT_SENS_ENABLE_LENGTH)
#define EEPROM_ADDR_EXT_SENS_UNIT_LENGTH          1

#define EEPROM_ADDR_PRUSALINK_IP_START            (EEPROM_ADDR_EXT_SENS_UNIT_START + EEPROM_ADDR_EXT_SENS_UNIT_LENGTH)
#define EEPROM_ADDR_PRUSALINK_IP_LENGTH           16    ///< IPv4 string (max 15) + 1 length byte

#define EEPROM_ADDR_PRUSALINK_KEY_START           (EEPROM_ADDR_PRUSALINK_IP_START + EEPROM_ADDR_PRUSALINK_IP_LENGTH)
#define EEPROM_ADDR_PRUSALINK_KEY_LENGTH          49    ///< API key (max 48) + 1 length byte

/* Behind the PrusaLink items (upstream has them directly behind EXT_SENS_UNIT), so a camera updated from an older variant keeps its PrusaLink settings */
#define EEPROM_ADDR_WIFI_EAP_ENABLE_START         (EEPROM_ADDR_PRUSALINK_KEY_START + EEPROM_ADDR_PRUSALINK_KEY_LENGTH)
#define EEPROM_ADDR_WIFI_EAP_ENABLE_LENGTH        1

#define EEPROM_ADDR_WIFI_EAP_IDENTITY_START       (EEPROM_ADDR_WIFI_EAP_ENABLE_START + EEPROM_ADDR_WIFI_EAP_ENABLE_LENGTH)
#define EEPROM_ADDR_WIFI_EAP_IDENTITY_LENGTH      65

#define EEPROM_ADDR_WIFI_EAP_USERNAME_START       (EEPROM_ADDR_WIFI_EAP_IDENTITY_START + EEPROM_ADDR_WIFI_EAP_IDENTITY_LENGTH)
#define EEPROM_ADDR_WIFI_EAP_USERNAME_LENGTH      65

#define EEPROM_ADDR_WIFI_EAP_PASSWORD_START       (EEPROM_ADDR_WIFI_EAP_USERNAME_START + EEPROM_ADDR_WIFI_EAP_USERNAME_LENGTH)
#define EEPROM_ADDR_WIFI_EAP_PASSWORD_LENGTH      65

#define EEPROM_ADDR_REFRESH_INTERVAL_U16_START    (EEPROM_ADDR_WIFI_EAP_PASSWORD_START + EEPROM_ADDR_WIFI_EAP_PASSWORD_LENGTH)  ///< refresh interval up to REFRESH_INTERVAL_MAX, from FW 1.1.4. After the FW update the value is 0xFFFF (new item)
#define EEPROM_ADDR_REFRESH_INTERVAL_U16_LENGTH   2                                                                             ///< how long is refresh interval [bytes]

#define EEPROM_ADDR_STREAM_FRAMESIZE_START        (EEPROM_ADDR_REFRESH_INTERVAL_U16_START + EEPROM_ADDR_REFRESH_INTERVAL_U16_LENGTH)    ///< frame size of the stream. After the FW update the value is 0xFF (new item) = same as the photo
#define EEPROM_ADDR_STREAM_FRAMESIZE_LENGTH       1

#define EEPROM_ADDR_TIMELAPS_CLEAN_START          (EEPROM_ADDR_STREAM_FRAMESIZE_START + EEPROM_ADDR_STREAM_FRAMESIZE_LENGTH)            ///< automatic deletion of the oldest videos. After the FW update the value is 0xFF (new item) = FACTORY_CFG_TIMELAPS_CLEAN
#define EEPROM_ADDR_TIMELAPS_CLEAN_LENGTH         1

#define EEPROM_SIZE (EEPROM_ADDR_REFRESH_INTERVAL_LENGTH + EEPROM_ADDR_FINGERPRINT_LENGTH + EEPROM_ADDR_TOKEN_LENGTH + \
                     EEPROM_ADDR_FRAMESIZE_LENGTH + EEPROM_ADDR_BRIGHTNESS_LENGTH + EEPROM_ADDR_CONTRAST_LENGTH + \
                     EEPROM_ADDR_SATURATION_LENGTH + EEPROM_ADDR_HMIRROR_LENGTH + EEPROM_ADDR_VFLIP_LENGTH + \
                     EEPROM_ADDR_LENSC_LENGTH + EEPROM_ADDR_EXPOSURE_CTRL_LENGTH + EEPROM_ADDR_PHOTO_QUALITY_LENGTH + \
                     EEPROM_ADDR_PHOTO_QUALITY_LENGTH + EEPROM_ADDR_WIFI_SSID_LENGTH + EEPROM_ADDR_WIFI_PASSWORD_LENGTH + \
                     EEPROM_ADDR_WIFI_ACTIVE_FLAG_LENGTH + EEPROM_ADDR_BASIC_AUTH_USERNAME_LENGTH + EEPROM_ADDR_BASIC_AUTH_PASSWORD_LENGTH + \
                     EEPROM_ADDR_BASIC_AUTH_ENABLE_FLAG_LENGTH + EEPROM_ADDR_FIRST_MCU_START_FLAG_LENGTH + \
                     EEPROM_ADDR_CAMERA_FLASH_ENABLE_LENGTH + EEPROM_ADDR_CAMERA_FLASH_TIME_LENGTH + \
                     EEPROM_ADDR_MDNS_RECORD_LENGTH + EEPROM_ADDR_AWB_ENABLE_LENGTH + EEPROM_ADDR_AWB_GAIN_ENABLE_LENGTH + \
                     EEPROM_ADDR_AWB_MODE_ENABLE_LENGTH + EEPROM_ADDR_BPC_ENABLE_LENGTH + EEPROM_ADDR_WPC_ENABLE_LENGTH + \
                     EEPROM_ADDR_RAW_GAMA_ENABLE_LENGTH + EEPROM_ADDR_AEC2_LENGTH + EEPROM_ADDR_AE_LEVEL_LENGTH + \
                     EEPROM_ADDR_AEC_VALUE_LENGTH + EEPROM_ADDR_GAIN_CTRL_LENGTH + EEPROM_ADDR_AGC_GAIN_LENGTH + EEPROM_ADDR_LOG_LEVEL_LENGTH + \
                     EEPROM_ADDR_HOSTNAME_LENGTH + EEPROM_ADDR_SERVICE_AP_ENABLE_LENGTH + EEPROM_ADDR_NETWORK_IP_METHOD_LENGTH +\
                     EEPROM_ADDR_NETWORK_STATIC_IP_LENGTH + EEPROM_ADDR_NETWORK_STATIC_MASK_LENGTH + EEPROM_ADDR_NETWORK_STATIC_GATEWAY_LENGTH + \
                     EEPROM_ADDR_NETWORK_STATIC_DNS_LENGTH + EEPROM_ADDR_IMAGE_ROTATION_LENGTH + EEPROM_ADDR_TIMELAPS_ENABLE_LENGTH + \
                     EEPROM_ADDR_EXT_SENS_ENABLE_LENGTH + EEPROM_ADDR_EXT_SENS_UNIT_LENGTH + \
                     EEPROM_ADDR_PRUSALINK_IP_LENGTH + EEPROM_ADDR_PRUSALINK_KEY_LENGTH + EEPROM_ADDR_WIFI_EAP_ENABLE_LENGTH + \
                     EEPROM_ADDR_WIFI_EAP_IDENTITY_LENGTH + EEPROM_ADDR_WIFI_EAP_USERNAME_LENGTH + EEPROM_ADDR_WIFI_EAP_PASSWORD_LENGTH + \
                     EEPROM_ADDR_REFRESH_INTERVAL_U16_LENGTH + EEPROM_ADDR_STREAM_FRAMESIZE_LENGTH + \
                     EEPROM_ADDR_TIMELAPS_CLEAN_LENGTH)    ///< how many bits do we need for eeprom memory

#endif

/* EOF */