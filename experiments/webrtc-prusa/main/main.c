/*
 * WebRTC test with Prusa Connect for the XIAO ESP32-S3 Sense with OV5640:
 * camera (YUV422, 320x240) -> software H.264 encoder (esp_h264, openh264) -> WebRTC (libpeer) -> Prusa Connect / Prusa app
 *
 * The signaling runs over the Socket.IO server of Prusa Connect (prusa_sig.cpp): the browser or the app sends the
 * webrtc REQUEST, the camera answers with the OFFER, the browser with the ANSWER and its candidates.
 * Status: /status (JSON)  log: /log  back to the previous firmware: /reboot (or "Reboot" in Prusa Connect)
 *
 * Installed with the web update of the camera firmware. The image is NOT marked as valid: every reboot (also a crash,
 * no WiFi after 60 s, or 60 min after the start) returns to the previous firmware (bootloader app rollback).
 * WiFi credentials, token and fingerprint are only read from the configuration of the camera firmware (NVS "eeprom"),
 * nothing is written.
 */

#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_camera.h"
#include "esp_h264_enc_single_sw.h"
#include "esp_h264_alloc.h"
#include "peer.h"
#include "app.h"

static const char *TAG = "webrtc";

#define PRUSA_FINGERPRINT_ADDR 1    /* EEPROM_ADDR_FINGERPRINT_START, length byte + max. 79 characters */
#define PRUSA_FINGERPRINT_LEN  80
#define PRUSA_TOKEN_ADDR       81   /* EEPROM_ADDR_TOKEN_START, length byte + max. 39 characters */
#define PRUSA_TOKEN_LEN        40

/* ---------- configuration ---------- */
#define WIFI_TIMEOUT_MS     60000              /* without WiFi: reboot = back to the previous firmware */
#define AUTO_REBOOT_MS      (60 * 60 * 1000)   /* reboot after 60 min = back to the previous firmware */
#define VIDEO_WIDTH         320
#define VIDEO_HEIGHT        240
#define VIDEO_FRAMESIZE     FRAMESIZE_QVGA
#define VIDEO_FPS           12                 /* frame rate requested by Prusa Connect */
#define VIDEO_GOP           12                 /* an IDR frame every second: a lost packet is repaired quickly */
#define VIDEO_BITRATE       300000             /* [bit/s] */
#define CAM_XCLK_HZ         20000000
#define SDP_MAX             8192
#define SIGNALING_TIMEOUT_MS 30000

/* configuration of the camera firmware: EEPROM emulation of Arduino (NVS namespace and blob "eeprom"), see mcu_cfg.h */
#define EE_SSID_ADDR        130
#define EE_SSID_LEN         33
#define EE_PASS_ADDR        163
#define EE_PASS_LEN         64

/* XIAO ESP32-S3 Sense camera pins, module_XIAO_ESP32-S3-cam.h */
#define CAM_PIN_XCLK  10
#define CAM_PIN_SIOD  40
#define CAM_PIN_SIOC  39
#define CAM_PIN_D0    15
#define CAM_PIN_D1    17
#define CAM_PIN_D2    18
#define CAM_PIN_D3    16
#define CAM_PIN_D4    14
#define CAM_PIN_D5    12
#define CAM_PIN_D6    11
#define CAM_PIN_D7    48
#define CAM_PIN_VSYNC 38
#define CAM_PIN_HREF  47
#define CAM_PIN_PCLK  13

/* OV5640 PLL (registers 0x3034..0x3037, 0x3108, 0x3824), the arguments of sensor->set_pll(), xclk 20 MHz.
 * SYSCLK = xclk / pre_div * mul / sys_div * 2 / 5 / 4, PCLK = SYSCLK * 4 / root_div / pclk_div.
 * The driver uses for YUV: QVGA..HVGA mul 8 (SYSCLK 16 MHz, PCLK 8 MHz), above HVGA mul 10, pre_div 2 (SYSCLK 10 MHz, PCLK 10 MHz).
 * With binning (all sizes up to 1280x960) a frame takes 2060 x 984 SYSCLK: fps = SYSCLK / 2027040 */

static char ip_text[20] = "";
static char mac_text[20] = "";
static EventGroupHandle_t wifi_events;
#define WIFI_CONNECTED_BIT BIT0

/* ---------- log for the web page ---------- */

#define LOG_BUF_SIZE (16 * 1024)
static char *log_buf;
static size_t log_len;
static portMUX_TYPE log_mux = portMUX_INITIALIZER_UNLOCKED;
static vprintf_like_t log_prev;

static int log_vprintf(const char *fmt, va_list args)
{
    char line[256];
    va_list copy;
    va_copy(copy, args);
    int n = vsnprintf(line, sizeof(line), fmt, copy);
    va_end(copy);
    if ((NULL != log_buf) && (n > 0)) {
        size_t len = ((size_t)n < sizeof(line)) ? (size_t)n : (sizeof(line) - 1);
        taskENTER_CRITICAL(&log_mux);
        if ((log_len + len) >= LOG_BUF_SIZE) {
            /* keep the second half */
            size_t keep = LOG_BUF_SIZE / 2;
            memmove(log_buf, &log_buf[log_len - keep], keep);
            log_len = keep;
        }
        memcpy(&log_buf[log_len], line, len);
        log_len += len;
        taskEXIT_CRITICAL(&log_mux);
    }
    return log_prev(fmt, args);
}

/* log of libpeer (LOG_REDIRECT) */
void peer_log(char *level_tag, const char *file_name, int line_number, const char *fmt, ...)
{
    char line[200];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    const char *file = strrchr(file_name, '/');
    file = (NULL != file) ? (file + 1) : file_name;
    if ((0 == strcmp(level_tag, "ERROR")) || (0 == strcmp(level_tag, "WARN"))) {
        ESP_LOGW("peer", "%s %s:%d %s", level_tag, file, line_number, line);
    } else {
        ESP_LOGI("peer", "%s %s:%d %s", level_tag, file, line_number, line);
    }
}

/* ---------- WiFi ---------- */

/* string of the EEPROM emulation: length byte, then the characters (Configuration::LoadString) */
static bool ee_string(const uint8_t *ee, size_t addr, size_t max_len, char *out, size_t out_size)
{
    uint8_t len = ee[addr];
    if ((0 == len) || (len >= max_len) || (len >= out_size)) {
        return false;
    }
    memcpy(out, &ee[addr + 1], len);
    out[len] = '\0';
    return true;
}

static char prusa_token[PRUSA_TOKEN_LEN + 1];
static char prusa_fingerprint[PRUSA_FINGERPRINT_LEN + 1];

static bool read_wifi_credentials(char *ssid, size_t ssid_size, char *pass, size_t pass_size)
{
    nvs_handle_t h;
    if (ESP_OK != nvs_open("eeprom", NVS_READONLY, &h)) {
        ESP_LOGE(TAG, "NVS namespace eeprom not found");
        return false;
    }
    size_t size = 0;
    bool ret = false;
    if ((ESP_OK == nvs_get_blob(h, "eeprom", NULL, &size)) && (size >= (EE_PASS_ADDR + EE_PASS_LEN))) {
        uint8_t *ee = malloc(size);
        if ((NULL != ee) && (ESP_OK == nvs_get_blob(h, "eeprom", ee, &size))) {
            uint8_t ssid_len = ee[EE_SSID_ADDR];
            uint8_t pass_len = ee[EE_PASS_ADDR];
            if ((ssid_len > 0) && (ssid_len < EE_SSID_LEN) && (ssid_len < ssid_size) && (pass_len < EE_PASS_LEN) && (pass_len < pass_size)) {
                memcpy(ssid, &ee[EE_SSID_ADDR + 1], ssid_len);
                ssid[ssid_len] = '\0';
                memcpy(pass, &ee[EE_PASS_ADDR + 1], pass_len);
                pass[pass_len] = '\0';
                ret = true;
            }
            if (!ee_string(ee, PRUSA_TOKEN_ADDR, PRUSA_TOKEN_LEN, prusa_token, sizeof(prusa_token)) ||
                !ee_string(ee, PRUSA_FINGERPRINT_ADDR, PRUSA_FINGERPRINT_LEN, prusa_fingerprint, sizeof(prusa_fingerprint))) {
                ESP_LOGE(TAG, "no Prusa Connect token or fingerprint in the configuration");
                prusa_token[0] = '\0';
            }
        }
        free(ee);
    }
    nvs_close(h);
    return ret;
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if ((WIFI_EVENT == base) && (WIFI_EVENT_STA_START == id)) {
        esp_wifi_connect();
    } else if ((WIFI_EVENT == base) && (WIFI_EVENT_STA_DISCONNECTED == id)) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
    } else if ((IP_EVENT == base) && (IP_EVENT_STA_GOT_IP == id)) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        snprintf(ip_text, sizeof(ip_text), IPSTR, IP2STR(&event->ip_info.ip));
        uint8_t mac[6];
        if (ESP_OK == esp_wifi_get_mac(WIFI_IF_STA, mac)) {
            snprintf(mac_text, sizeof(mac_text), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        }
        ESP_LOGI(TAG, "IP %s", ip_text);
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
    }
}

static bool wifi_start(void)
{
    char ssid[EE_SSID_LEN + 1];
    char pass[EE_PASS_LEN + 1];
    if (false == read_wifi_credentials(ssid, sizeof(ssid), pass, sizeof(pass))) {
        ESP_LOGE(TAG, "no WiFi credentials");
        return false;
    }

    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(netif, "prusa-esp32cam");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL));

    wifi_config_t wc = { 0 };
    strlcpy((char *)wc.sta.ssid, ssid, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, pass, sizeof(wc.sta.password));
    wc.sta.threshold.authmode = (0 == pass[0]) ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_PSK;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    /* full power, the same as during the stream of the camera firmware */
    esp_wifi_set_ps(WIFI_PS_NONE);

    EventBits_t bits = xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, pdMS_TO_TICKS(WIFI_TIMEOUT_MS));
    return (0 != (bits & WIFI_CONNECTED_BIT));
}

/* ---------- WebRTC ---------- */

typedef enum {
    CMD_NONE = 0,
    CMD_OFFER,                  /* new peer connection, SDP offer to sdp_buf */
    CMD_ANSWER,                 /* SDP answer of the browser in sdp_buf */
    CMD_HANGUP,                 /* end the session */
    CMD_CANDIDATE,              /* trickled candidate of the browser in cand_buf */
} pc_cmd_t;

static PeerConnection *pc;                  /* protected by pc_mutex */
static SemaphoreHandle_t pc_mutex;
static SemaphoreHandle_t cmd_mutex;         /* one signaling request at a time */
static SemaphoreHandle_t cmd_done;
static volatile pc_cmd_t cmd = CMD_NONE;
static volatile int cmd_result;
static char *sdp_buf;                       /* SDP_MAX, PSRAM */
static char cand_buf[600];
static app_ice_server_t ice_servers[APP_ICE_SERVERS_MAX];   /* used by peer_connection_create_offer() */
static int ice_server_count;
static volatile PeerConnectionState pc_state = PEER_CONNECTION_CLOSED;
static volatile uint32_t sessions;
static volatile int64_t connected_since;

/* statistics of the current session */
static volatile uint32_t st_frames;
static volatile uint32_t st_idr;
static volatile uint64_t st_bytes;
static volatile uint64_t st_encode_us;
static volatile uint32_t st_encode_max_us;
static volatile uint32_t st_send_errors;
static volatile float st_fps;               /* over the last second */
static volatile float st_kbps;
static volatile float cam_fps;

static void on_state_change(PeerConnectionState state, void *user_data)
{
    ESP_LOGI(TAG, "peer connection: %s", peer_connection_state_to_string(state));
    if ((PEER_CONNECTION_CONNECTED == state) && (PEER_CONNECTION_CONNECTED != pc_state)) {
        connected_since = esp_timer_get_time();
        st_frames = 0;
        st_idr = 0;
        st_bytes = 0;
        st_encode_us = 0;
        st_encode_max_us = 0;
        st_send_errors = 0;
    }
    pc_state = state;
}

static void on_request_keyframe(void *user_data)
{
    ESP_LOGI(TAG, "browser requests a key frame (PLI/FIR)");
}

/* the peer connection runs in one task: creation (key generation), ICE, DTLS handshake, RTCP */
static void pc_task(void *arg)
{
    for (;;) {
        pc_cmd_t c = cmd;
        if (CMD_OFFER == c) {
            int64_t t0 = esp_timer_get_time();
            xSemaphoreTake(pc_mutex, portMAX_DELAY);
            if (NULL != pc) {
                peer_connection_destroy(pc);
                pc = NULL;
            }
            pc_state = PEER_CONNECTION_NEW;
            PeerConfiguration config = {
                .ice_servers = { { 0 } },
                .audio_codec = CODEC_NONE,
                .video_codec = CODEC_H264,
                .datachannel = DATA_CHANNEL_NONE,
                .on_request_keyframe = on_request_keyframe,
            };
            for (int i = 0; (i < ice_server_count) && (i < APP_ICE_SERVERS_MAX); i++) {
                config.ice_servers[i].urls = ice_servers[i].urls;
            }
            pc = peer_connection_create(&config);
            cmd_result = -1;
            if (NULL != pc) {
                peer_connection_oniceconnectionstatechange(pc, on_state_change);
                const char *offer = peer_connection_create_offer(pc);
                if ((NULL != offer) && (strlen(offer) < SDP_MAX)) {
                    strlcpy(sdp_buf, offer, SDP_MAX);
                    cmd_result = 0;
                    sessions++;
                }
            }
            xSemaphoreGive(pc_mutex);
            ESP_LOGI(TAG, "offer created in %" PRId64 " ms, free internal %u B, free PSRAM %u B", (esp_timer_get_time() - t0) / 1000,
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
            cmd = CMD_NONE;
            xSemaphoreGive(cmd_done);
        } else if (CMD_HANGUP == c) {
            xSemaphoreTake(pc_mutex, portMAX_DELAY);
            if (NULL != pc) {
                peer_connection_destroy(pc);
                pc = NULL;
            }
            pc_state = PEER_CONNECTION_CLOSED;
            xSemaphoreGive(pc_mutex);
            ESP_LOGI(TAG, "session ended");
            cmd_result = 0;
            cmd = CMD_NONE;
            xSemaphoreGive(cmd_done);
        } else if (CMD_CANDIDATE == c) {
            xSemaphoreTake(pc_mutex, portMAX_DELAY);
            cmd_result = -1;
            if (NULL != pc) {
                cmd_result = peer_connection_add_ice_candidate(pc, cand_buf);
            }
            xSemaphoreGive(pc_mutex);
            cmd = CMD_NONE;
            xSemaphoreGive(cmd_done);
        } else if (CMD_ANSWER == c) {
            xSemaphoreTake(pc_mutex, portMAX_DELAY);
            cmd_result = -1;
            if (NULL != pc) {
                peer_connection_set_remote_description(pc, sdp_buf, SDP_TYPE_ANSWER);
                cmd_result = 0;
            }
            xSemaphoreGive(pc_mutex);
            cmd = CMD_NONE;
            xSemaphoreGive(cmd_done);
        }

        xSemaphoreTake(pc_mutex, portMAX_DELAY);
        if (NULL != pc) {
            peer_connection_loop(pc);
        }
        xSemaphoreGive(pc_mutex);
        vTaskDelay(1);
    }
}

static int pc_command(pc_cmd_t c)
{
    xSemaphoreTake(cmd_done, 0);
    cmd = c;
    if (pdTRUE != xSemaphoreTake(cmd_done, pdMS_TO_TICKS(SIGNALING_TIMEOUT_MS))) {
        ESP_LOGE(TAG, "signaling command %d: timeout", (int)c);
        return -1;
    }
    return cmd_result;
}

/* ---------- interface for the signaling (app.h), one command at a time ---------- */

int app_webrtc_offer(const app_ice_server_t *servers, int count, char *sdp, size_t sdp_size)
{
    xSemaphoreTake(cmd_mutex, portMAX_DELAY);
    ice_server_count = (count < APP_ICE_SERVERS_MAX) ? count : APP_ICE_SERVERS_MAX;
    memcpy(ice_servers, servers, ice_server_count * sizeof(ice_servers[0]));
    int ret = pc_command(CMD_OFFER);
    if ((0 == ret) && (strlen(sdp_buf) < sdp_size)) {
        strlcpy(sdp, sdp_buf, sdp_size);
    } else {
        ret = -1;
    }
    xSemaphoreGive(cmd_mutex);
    return ret;
}

int app_webrtc_answer(const char *sdp)
{
    if (strlen(sdp) >= SDP_MAX) {
        return -1;
    }
    xSemaphoreTake(cmd_mutex, portMAX_DELAY);
    strlcpy(sdp_buf, sdp, SDP_MAX);
    int ret = pc_command(CMD_ANSWER);
    xSemaphoreGive(cmd_mutex);
    return ret;
}

int app_webrtc_candidate(const char *candidate)
{
    if (strlen(candidate) >= sizeof(cand_buf)) {
        return -1;
    }
    xSemaphoreTake(cmd_mutex, portMAX_DELAY);
    strlcpy(cand_buf, candidate, sizeof(cand_buf));
    int ret = pc_command(CMD_CANDIDATE);
    xSemaphoreGive(cmd_mutex);
    return ret;
}

void app_webrtc_hangup(void)
{
    xSemaphoreTake(cmd_mutex, portMAX_DELAY);
    pc_command(CMD_HANGUP);
    xSemaphoreGive(cmd_mutex);
}

const char *app_webrtc_state(void)
{
    return peer_connection_state_to_string(pc_state);
}

const char *app_ip(void)
{
    return ip_text;
}

const char *app_mac(void)
{
    return mac_text;
}

int app_wifi_percent(void)
{
    int rssi = 0;
    if (ESP_OK != esp_wifi_sta_get_rssi(&rssi)) {
        return 0;
    }
    /* the same as WiFiMngt::Rssi2Percent: -100 dBm = 0 %, -50 dBm = 100 % */
    int q = 2 * (rssi + 100);
    return (q < 0) ? 0 : ((q > 100) ? 100 : q);
}

void app_mask(const char *in, char *out, size_t size)
{
    snprintf(out, size, "%.4s***", in);
}

/* ---------- camera and encoder ---------- */

static esp_err_t camera_start(framesize_t frame_size)
{
    camera_config_t config = {
        .pin_pwdn = -1,
        .pin_reset = -1,
        .pin_xclk = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD,
        .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7 = CAM_PIN_D7,
        .pin_d6 = CAM_PIN_D6,
        .pin_d5 = CAM_PIN_D5,
        .pin_d4 = CAM_PIN_D4,
        .pin_d3 = CAM_PIN_D3,
        .pin_d2 = CAM_PIN_D2,
        .pin_d1 = CAM_PIN_D1,
        .pin_d0 = CAM_PIN_D0,
        .pin_vsync = CAM_PIN_VSYNC,
        .pin_href = CAM_PIN_HREF,
        .pin_pclk = CAM_PIN_PCLK,
        .xclk_freq_hz = CAM_XCLK_HZ,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_YUV422,
        .frame_size = frame_size,
        .jpeg_quality = 12,
        .fb_count = 2,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_LATEST,
    };
    esp_err_t err = esp_camera_init(&config);
    if (ESP_OK != err) {
        return err;
    }
    /* the image the right way up as in the camera firmware (180 degree with mirror + flip in the sensor) */
    sensor_t *s = esp_camera_sensor_get();
    if (NULL != s) {
        s->set_vflip(s, 1);
        s->set_hmirror(s, 1);
    }
    return ESP_OK;
}

static esp_err_t camera_fast(void)
{
    /* OV5640 PLL: SYSCLK 48 MHz, PCLK 16 MHz = 23.7 fps at 320x240 (h264-test run 4), the driver uses 16/8 MHz = 7.9 fps */
    sensor_t *s = esp_camera_sensor_get();
    if ((NULL == s) || (NULL == s->set_pll)) {
        return ESP_FAIL;
    }
    return (0 == s->set_pll(s, 0, 24, 1, 0, 1, 1, 1, 6)) ? ESP_OK : ESP_FAIL;
}

/* YUYV (YUV422 packed) -> I420 (YUV420 planar), chroma of the even lines */
static void yuyv_to_i420(const uint8_t *src, uint8_t *dst, int w, int h)
{
    uint8_t *y = dst;
    uint8_t *u = dst + (w * h);
    uint8_t *v = u + ((w / 2) * (h / 2));
    for (int row = 0; row < h; row++) {
        const uint8_t *s = src + (row * w * 2);
        if (0 == (row & 1)) {
            for (int x = 0; x < w; x += 2) {
                *y++ = s[0];
                *u++ = s[1];
                *y++ = s[2];
                *v++ = s[3];
                s += 4;
            }
        } else {
            for (int x = 0; x < w; x += 2) {
                *y++ = s[0];
                *y++ = s[2];
                s += 4;
            }
        }
    }
}

static void video_task(void *arg)
{
    esp_h264_enc_handle_t enc = NULL;
    esp_h264_enc_in_frame_t in_frame = { 0 };
    esp_h264_enc_out_frame_t out_frame = { 0 };
    uint32_t in_len = (VIDEO_WIDTH * VIDEO_HEIGHT * 3) / 2;
    in_frame.raw_data.buffer = esp_h264_aligned_calloc(16, 1, in_len, &in_frame.raw_data.len, MALLOC_CAP_SPIRAM);
    out_frame.raw_data.buffer = esp_h264_aligned_calloc(16, 1, VIDEO_WIDTH * VIDEO_HEIGHT, &out_frame.raw_data.len, MALLOC_CAP_SPIRAM);
    if ((NULL == in_frame.raw_data.buffer) || (NULL == out_frame.raw_data.buffer)) {
        ESP_LOGE(TAG, "no memory for the video buffers");
        vTaskDelete(NULL);
        return;
    }
    esp_h264_enc_sw_tune.threads = 1;
    esp_h264_enc_sw_tune.slices = 1;
    esp_h264_enc_sw_tune.adaptive_quant = true;
    esp_h264_enc_sw_tune.yuv_cache_internal = false;

    const int64_t frame_us = 1000000 / VIDEO_FPS;
    int64_t next = esp_timer_get_time();
    int64_t stat_start = next;
    uint32_t stat_frames = 0;
    uint64_t stat_bytes = 0;
    uint32_t cam_frames = 0;
    int64_t cam_start = next;

    for (;;) {
        if (PEER_CONNECTION_CONNECTED != pc_state) {
            if (NULL != enc) {
                esp_h264_enc_close(enc);
                esp_h264_enc_del(enc);
                enc = NULL;
                ESP_LOGI(TAG, "encoder stopped");
            }
            /* the camera keeps running: exposure */
            camera_fb_t *fb = esp_camera_fb_get();
            if (NULL != fb) {
                esp_camera_fb_return(fb);
                cam_frames++;
            }
            int64_t now = esp_timer_get_time();
            if ((now - cam_start) >= 2000000) {
                cam_fps = cam_frames * 1e6f / (now - cam_start);
                cam_frames = 0;
                cam_start = now;
            }
            st_fps = 0;
            st_kbps = 0;
            next = now;
            stat_start = now;
            stat_frames = 0;
            stat_bytes = 0;
            continue;
        }

        if (NULL == enc) {
            /* a new encoder for each session: it starts with an IDR frame (SPS, PPS) */
            esp_h264_enc_cfg_sw_t cfg = {
                .pic_type = ESP_H264_RAW_FMT_I420,
                .gop = VIDEO_GOP,
                .fps = VIDEO_FPS,
                .res = { .width = VIDEO_WIDTH, .height = VIDEO_HEIGHT },
                .rc = { .bitrate = VIDEO_BITRATE, .qp_min = 26, .qp_max = 42 },
            };
            esp_h264_err_t ret = esp_h264_enc_sw_new(&cfg, &enc);
            if (ESP_H264_ERR_OK == ret) {
                ret = esp_h264_enc_open(enc);
            }
            if (ESP_H264_ERR_OK != ret) {
                ESP_LOGE(TAG, "encoder init failed: %d", ret);
                if (NULL != enc) {
                    esp_h264_enc_del(enc);
                    enc = NULL;
                }
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            ESP_LOGI(TAG, "encoder started, free internal %u B, free PSRAM %u B",
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }

        /* frame rate: VIDEO_FPS, not faster */
        int64_t now = esp_timer_get_time();
        if (now < next) {
            vTaskDelay(pdMS_TO_TICKS(((next - now) / 1000) + 1));
            continue;
        }
        next += frame_us;
        if (next < now) {
            next = now + frame_us;
        }

        camera_fb_t *fb = esp_camera_fb_get();
        if (NULL == fb) {
            continue;
        }
        if ((fb->width != VIDEO_WIDTH) || (fb->height != VIDEO_HEIGHT)) {
            esp_camera_fb_return(fb);
            continue;
        }
        yuyv_to_i420(fb->buf, in_frame.raw_data.buffer, VIDEO_WIDTH, VIDEO_HEIGHT);
        esp_camera_fb_return(fb);

        int64_t t0 = esp_timer_get_time();
        in_frame.pts = (uint32_t)(t0 / 1000);
        esp_h264_err_t ret = esp_h264_enc_process(enc, &in_frame, &out_frame);
        int64_t t1 = esp_timer_get_time();
        if (ESP_H264_ERR_OK != ret) {
            ESP_LOGE(TAG, "encoding failed: %d", ret);
            continue;
        }

        int sent = -1;
        xSemaphoreTake(pc_mutex, portMAX_DELAY);
        if (NULL != pc) {
            sent = peer_connection_send_video(pc, out_frame.raw_data.buffer, out_frame.length);
        }
        xSemaphoreGive(pc_mutex);
        if (sent < 0) {
            st_send_errors++;
        }

        st_frames++;
        st_bytes += out_frame.length;
        st_encode_us += (t1 - t0);
        if ((uint32_t)(t1 - t0) > st_encode_max_us) {
            st_encode_max_us = (uint32_t)(t1 - t0);
        }
        if ((ESP_H264_FRAME_TYPE_IDR == out_frame.frame_type) || (ESP_H264_FRAME_TYPE_I == out_frame.frame_type)) {
            st_idr++;
        }
        stat_frames++;
        stat_bytes += out_frame.length;
        if ((t1 - stat_start) >= 1000000) {
            st_fps = stat_frames * 1e6f / (t1 - stat_start);
            st_kbps = stat_bytes * 8e3f / (t1 - stat_start);
            stat_frames = 0;
            stat_bytes = 0;
            stat_start = t1;
        }
    }
}

/* ---------- web server ---------- */

static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, "WebRTC Prusa test: open the camera in Prusa Connect or the Prusa app.\n/status  /log  /reboot (back to the previous firmware)\n");
}

static esp_err_t status_handler(httpd_req_t *req)
{
    char buf[1100];
    char prusa[400];
    sig_status_json(prusa, sizeof(prusa));
    uint32_t frames = st_frames;
    const esp_app_desc_t *app = esp_app_get_description();
    snprintf(buf, sizeof(buf),
             "{\"build\":\"%s %s\",\"uptime\":%" PRIu64 ",\"state\":\"%s\",\"sessions\":%" PRIu32 ",\"connected_s\":%" PRIu64 ","
             "\"cam_fps\":%.1f,\"fps\":%.1f,\"kbps\":%.0f,\"frames\":%" PRIu32 ",\"idr\":%" PRIu32 ",\"enc_ms\":%.1f,\"enc_max_ms\":%.1f,"
             "\"send_errors\":%" PRIu32 ",\"free_internal\":%u,\"min_free_internal\":%u,\"free_psram\":%u,%s}",
             app->date, app->time, esp_timer_get_time() / 1000000ULL, peer_connection_state_to_string(pc_state), sessions,
             (PEER_CONNECTION_CONNECTED == pc_state) ? (uint64_t)((esp_timer_get_time() - connected_since) / 1000000) : 0ULL,
             cam_fps, st_fps, st_kbps, frames, st_idr, (frames > 0) ? (st_encode_us / 1000.0f / frames) : 0.0f, st_encode_max_us / 1000.0f,
             st_send_errors, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), prusa);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, buf);
}

static esp_err_t log_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_send(req, (NULL != log_buf) ? log_buf : "", (NULL != log_buf) ? log_len : 0);
}

static void reboot_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

static esp_err_t reboot_handler(httpd_req_t *req)
{
    httpd_resp_sendstr(req, "Reboot, the previous firmware starts again\n");
    xTaskCreate(reboot_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static void web_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.core_id = 0;
    config.stack_size = 8192;
    if (ESP_OK != httpd_start(&server, &config)) {
        ESP_LOGE(TAG, "web server failed");
        return;
    }
    const httpd_uri_t uris[] = {
        { .uri = "/",       .method = HTTP_GET,  .handler = root_handler },
        { .uri = "/status", .method = HTTP_GET,  .handler = status_handler },
        { .uri = "/log",    .method = HTTP_GET,  .handler = log_handler },
        { .uri = "/reboot", .method = HTTP_GET,  .handler = reboot_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(server, &uris[i]);
    }
}

void app_main(void)
{
    log_buf = heap_caps_malloc(LOG_BUF_SIZE, MALLOC_CAP_SPIRAM);
    log_prev = esp_log_set_vprintf(log_vprintf);
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (ESP_OK == esp_ota_get_state_partition(running, &state)) {
        ESP_LOGI(TAG, "partition %s, OTA state %d (not marked as valid: the next reboot returns to the previous firmware)", running->label, (int)state);
    }

    /* the NVS of the camera firmware is used as it is. Never erased here */
    if (ESP_OK != nvs_flash_init()) {
        ESP_LOGE(TAG, "NVS init failed, reboot");
        esp_restart();
    }

    if (false == wifi_start()) {
        ESP_LOGE(TAG, "no WiFi, reboot to the previous firmware");
        esp_restart();
    }

    sdp_buf = heap_caps_calloc(1, SDP_MAX, MALLOC_CAP_SPIRAM);
    pc_mutex = xSemaphoreCreateMutex();
    cmd_mutex = xSemaphoreCreateMutex();
    cmd_done = xSemaphoreCreateBinary();
    if ((NULL == sdp_buf) || (NULL == pc_mutex) || (NULL == cmd_mutex) || (NULL == cmd_done) || (0 != peer_init())) {
        ESP_LOGE(TAG, "init failed, reboot");
        esp_restart();
    }

    if ((ESP_OK != camera_start(VIDEO_FRAMESIZE)) || (ESP_OK != camera_fast())) {
        ESP_LOGE(TAG, "camera init failed");
    }

    web_start();

    /* encoder on core 1, WiFi, web server and the peer connection on core 0 */
    if ((pdPASS != xTaskCreatePinnedToCore(pc_task, "peer", 16 * 1024, NULL, 6, NULL, 0)) ||
        (pdPASS != xTaskCreatePinnedToCore(video_task, "video", 16 * 1024, NULL, 5, NULL, 1))) {
        ESP_LOGE(TAG, "task creation failed, free internal %u B (largest block %u B)",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    }
    if ('\0' != prusa_token[0]) {
        sig_start(prusa_token, prusa_fingerprint);
    }

    ESP_LOGI(TAG, "ready: http://%s/, free internal %u B (largest block %u B), free PSRAM %u B", ip_text,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    while ((esp_timer_get_time() / 1000) < AUTO_REBOOT_MS) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "60 min: reboot to the previous firmware");
    esp_restart();
}
