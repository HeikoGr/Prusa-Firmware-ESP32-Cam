/*
 * H.264 test for the XIAO ESP32-S3 Sense with OV5640: camera (YUV422) -> software H.264 encoder (esp_h264, openh264)
 *
 * Measures the frame rate, the encoding time and the bit rate for several resolutions and input formats.
 * Results: http://<ip>/  H.264 streams: http://<ip>/h264?n=0..  Back to the previous firmware: http://<ip>/reboot
 *
 * Installed with the web update of the camera firmware. The image is NOT marked as valid: every reboot (also a crash,
 * no WiFi after 60 s, or 30 min after the start) returns to the previous firmware (bootloader app rollback).
 * The WiFi credentials are only read from the configuration of the camera firmware (NVS "eeprom"), nothing is written.
 */

#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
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
#include "esp_pthread.h"

static const char *TAG = "h264test";

/* ---------- configuration ---------- */
#define TEST_SECONDS        15                 /* duration of one test [s] */
#define CAPTURE_MAX         (768 * 1024)       /* H.264 stream kept for the download, for each test [B] */
#define WIFI_TIMEOUT_MS     60000              /* without WiFi: reboot = back to the previous firmware */
#define AUTO_REBOOT_MS      (30 * 60 * 1000)   /* reboot after 30 min = back to the previous firmware */
#define ENC_FPS             12                 /* frame rate requested by Prusa Connect (WebRTC, TURN) */
#define ENC_GOP             12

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

typedef struct {
    const char *name;
    framesize_t frame_size;
    uint16_t width;
    uint16_t height;
    esp_h264_raw_format_t format;
    uint32_t bitrate;           /* [bit/s] */
    int threads;                /* openh264 threads */
    int slices;                 /* slices per frame */
    bool aq;                    /* adaptive quantization */
    /* results */
    bool done;
    char error[64];
    float camera_fps;           /* camera alone, without the encoder */
    uint32_t frames;
    uint32_t idr_frames;
    uint64_t bytes;
    uint64_t time_us;
    uint64_t capture_us;        /* waiting for the frame from the camera */
    uint64_t convert_us;        /* YUYV -> I420 or copy */
    uint64_t encode_us;
    uint32_t encode_max_us;
    bool in_psram;              /* input buffer of the encoder in PSRAM */
    size_t min_free_internal;
    size_t min_free_psram;
    size_t largest_internal;    /* largest free block of the internal RAM before the encoder */
    uint8_t *capture;           /* H.264 Annex B stream, the first CAPTURE_MAX B */
    size_t capture_len;
} test_t;

static test_t tests[] = {
    { .name = "QVGA I420 1T",    .frame_size = FRAMESIZE_QVGA, .width = 320, .height = 240, .format = ESP_H264_RAW_FMT_I420, .bitrate = 300000, .threads = 1, .slices = 1, .aq = true },
    { .name = "QVGA I420 1T-AQ", .frame_size = FRAMESIZE_QVGA, .width = 320, .height = 240, .format = ESP_H264_RAW_FMT_I420, .bitrate = 300000, .threads = 1, .slices = 1, .aq = false },
    { .name = "QVGA I420 2T",    .frame_size = FRAMESIZE_QVGA, .width = 320, .height = 240, .format = ESP_H264_RAW_FMT_I420, .bitrate = 300000, .threads = 2, .slices = 2, .aq = false },
    { .name = "QVGA YUYV 2T",    .frame_size = FRAMESIZE_QVGA, .width = 320, .height = 240, .format = ESP_H264_RAW_FMT_YUYV, .bitrate = 300000, .threads = 2, .slices = 2, .aq = false },
    { .name = "HVGA I420 2T",    .frame_size = FRAMESIZE_HVGA, .width = 480, .height = 320, .format = ESP_H264_RAW_FMT_I420, .bitrate = 450000, .threads = 2, .slices = 2, .aq = false },
    { .name = "VGA I420 2T",     .frame_size = FRAMESIZE_VGA,  .width = 640, .height = 480, .format = ESP_H264_RAW_FMT_I420, .bitrate = 600000, .threads = 2, .slices = 2, .aq = false },
    { .name = "VGA I420 1T",     .frame_size = FRAMESIZE_VGA,  .width = 640, .height = 480, .format = ESP_H264_RAW_FMT_I420, .bitrate = 600000, .threads = 1, .slices = 1, .aq = false },
};
#define TEST_COUNT (sizeof(tests) / sizeof(tests[0]))

static volatile int current_test = -1;   /* -1 = not started, TEST_COUNT = all done */
static char ip_text[20] = "";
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

/* ---------- WiFi ---------- */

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

/* ---------- web server ---------- */

static void append(char *buf, size_t size, size_t *pos, const char *fmt, ...)
{
    if (*pos >= size) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(&buf[*pos], size - *pos, fmt, args);
    va_end(args);
    if (n > 0) {
        *pos += ((size_t)n < (size - *pos)) ? (size_t)n : (size - *pos - 1);
    }
}

static esp_err_t root_handler(httpd_req_t *req)
{
    const size_t size = 6000;
    char *buf = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    if (NULL == buf) {
        return httpd_resp_send_500(req);
    }
    size_t pos = 0;
    const esp_app_desc_t *app = esp_app_get_description();
    append(buf, size, &pos, "H.264 test, ESP-IDF %s, %s %s\n", app->idf_ver, app->date, app->time);
    append(buf, size, &pos, "CPU 240 MHz, caches I %d KB / D %d KB, line %d B, encoder: esp_h264 software (openh264), target %d fps, GOP %d\n",
           CONFIG_ESP32S3_INSTRUCTION_CACHE_SIZE / 1024, CONFIG_ESP32S3_DATA_CACHE_SIZE / 1024, CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE, ENC_FPS, ENC_GOP);
    append(buf, size, &pos, "uptime %" PRIu64 " s, free internal %u B, free PSRAM %u B\n",
           esp_timer_get_time() / 1000000ULL, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    if (current_test < 0) {
        append(buf, size, &pos, "state: waiting for the start\n\n");
    } else if (current_test < (int)TEST_COUNT) {
        append(buf, size, &pos, "state: running test %d of %d (%s), %d s each\n\n", current_test + 1, (int)TEST_COUNT, tests[current_test].name, TEST_SECONDS);
    } else {
        append(buf, size, &pos, "state: done. /reboot returns to the previous firmware (automatic after 30 min)\n\n");
    }

    append(buf, size, &pos, "%-16s %7s %7s %8s %8s %8s %8s %8s %7s %5s %6s %9s %9s\n",
           "test", "cam fps", "fps", "enc-only", "capt ms", "conv ms", "enc ms", "enc max", "kbit/s", "IDR", "PSRAM", "min int", "min PSRAM");
    for (int i = 0; i < (int)TEST_COUNT; i++) {
        test_t *t = &tests[i];
        if (('\0' != t->error[0])) {
            append(buf, size, &pos, "%-16s error: %s (largest internal block %u B)\n", t->name, t->error, (unsigned)t->largest_internal);
            continue;
        }
        if ((0 == t->frames) || (0 == t->time_us)) {
            append(buf, size, &pos, "%-16s -\n", t->name);
            continue;
        }
        float secs = t->time_us / 1e6f;
        append(buf, size, &pos, "%-16s %7.1f %7.2f %8.2f %8.1f %8.1f %8.1f %8.1f %7.0f %5" PRIu32 " %6s %9u %9u%s\n",
               t->name, t->camera_fps, t->frames / secs, 1e6f * t->frames / (float)t->encode_us,
               t->capture_us / 1000.0f / t->frames, t->convert_us / 1000.0f / t->frames, t->encode_us / 1000.0f / t->frames,
               t->encode_max_us / 1000.0f, (t->bytes * 8.0f / 1000.0f) / secs, t->idr_frames, t->in_psram ? "yes" : "no",
               (unsigned)t->min_free_internal, (unsigned)t->min_free_psram, t->done ? "" : " (running)");
    }
    append(buf, size, &pos, "\ncam fps: camera alone. fps: camera + conversion + encoder. enc-only: 1000 / enc ms, the encoder without waiting for the camera\n"
           "1T/2T: openh264 threads (2T with 2 slices), -AQ / 2T: adaptive quantization off. ms: average for each frame. Log: /log\n");
    append(buf, size, &pos, "streams: /h264?n=0..%d (H.264 Annex B, the first %d KB)\n", (int)TEST_COUNT - 1, CAPTURE_MAX / 1024);

    httpd_resp_set_type(req, "text/plain");
    esp_err_t ret = httpd_resp_send(req, buf, pos);
    heap_caps_free(buf);
    return ret;
}

static esp_err_t h264_handler(httpd_req_t *req)
{
    char query[16] = "";
    char value[4] = "";
    int n = -1;
    if ((ESP_OK == httpd_req_get_url_query_str(req, query, sizeof(query))) && (ESP_OK == httpd_query_key_value(query, "n", value, sizeof(value)))) {
        n = atoi(value);
    }
    if ((n < 0) || (n >= (int)TEST_COUNT) || (false == tests[n].done) || (NULL == tests[n].capture)) {
        return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "no stream");
    }
    httpd_resp_set_type(req, "video/h264");
    return httpd_resp_send(req, (const char *)tests[n].capture, tests[n].capture_len);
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
    config.stack_size = 6144;
    if (ESP_OK != httpd_start(&server, &config)) {
        ESP_LOGE(TAG, "web server failed");
        return;
    }
    const httpd_uri_t uris[] = {
        { .uri = "/",       .method = HTTP_GET, .handler = root_handler },
        { .uri = "/h264",   .method = HTTP_GET, .handler = h264_handler },
        { .uri = "/reboot", .method = HTTP_GET, .handler = reboot_handler },
        { .uri = "/log",    .method = HTTP_GET, .handler = log_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(server, &uris[i]);
    }
}

/* ---------- camera ---------- */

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
        .xclk_freq_hz = 20000000,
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

static void update_min_heap(test_t *t)
{
    size_t internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    if ((0 == t->min_free_internal) || (internal < t->min_free_internal)) {
        t->min_free_internal = internal;
    }
    if ((0 == t->min_free_psram) || (psram < t->min_free_psram)) {
        t->min_free_psram = psram;
    }
}

static void run_test(test_t *t)
{
    esp_h264_enc_handle_t enc = NULL;
    esp_h264_enc_in_frame_t in_frame = { 0 };
    esp_h264_enc_out_frame_t out_frame = { 0 };

    if (ESP_OK != camera_start(t->frame_size)) {
        snprintf(t->error, sizeof(t->error), "camera init failed");
        return;
    }

    /* camera alone: frame rate, the exposure settles in the meantime */
    int64_t start = esp_timer_get_time();
    int count = 0;
    while ((esp_timer_get_time() - start) < 3000000) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (NULL != fb) {
            if ((fb->width != t->width) || (fb->height != t->height)) {
                snprintf(t->error, sizeof(t->error), "frame %ux%u instead of %ux%u", fb->width, fb->height, t->width, t->height);
                esp_camera_fb_return(fb);
                goto end;
            }
            esp_camera_fb_return(fb);
            count++;
        }
    }
    t->camera_fps = count / ((esp_timer_get_time() - start) / 1e6f);

    esp_h264_enc_cfg_sw_t cfg = {
        .pic_type = t->format,
        .gop = ENC_GOP,
        .fps = ENC_FPS,
        .res = { .width = t->width, .height = t->height },
        .rc = { .bitrate = t->bitrate, .qp_min = 26, .qp_max = 42 },
    };

    /* input: internal RAM when it fits (faster), otherwise PSRAM */
    in_frame.raw_data.len = (uint32_t)(t->width * t->height * ESP_H264_GET_BPP_BY_PIC_TYPE(t->format));
    uint32_t in_len = in_frame.raw_data.len;
    in_frame.raw_data.buffer = NULL;
    if ((in_len + 64 * 1024) < heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)) {
        in_frame.raw_data.buffer = esp_h264_aligned_calloc(16, 1, in_len, &in_frame.raw_data.len, MALLOC_CAP_INTERNAL);
    }
    t->in_psram = (NULL == in_frame.raw_data.buffer);
    if (NULL == in_frame.raw_data.buffer) {
        in_frame.raw_data.buffer = esp_h264_aligned_calloc(16, 1, in_len, &in_frame.raw_data.len, MALLOC_CAP_SPIRAM);
    }
    out_frame.raw_data.len = t->width * t->height;
    out_frame.raw_data.buffer = esp_h264_aligned_calloc(16, 1, out_frame.raw_data.len, &out_frame.raw_data.len, MALLOC_CAP_SPIRAM);
    t->capture = heap_caps_malloc(CAPTURE_MAX, MALLOC_CAP_SPIRAM);
    if ((NULL == in_frame.raw_data.buffer) || (NULL == out_frame.raw_data.buffer) || (NULL == t->capture)) {
        snprintf(t->error, sizeof(t->error), "no memory for the buffers");
        goto end;
    }

    esp_h264_enc_sw_tune.threads = t->threads;
    esp_h264_enc_sw_tune.slices = t->slices;
    esp_h264_enc_sw_tune.adaptive_quant = t->aq;
    esp_h264_enc_sw_tune.yuv_cache_internal = true;
    /* threads of openh264 (pthread): larger stack than the default 3 KB, on any core */
    esp_pthread_cfg_t pcfg = esp_pthread_get_default_config();
    pcfg.stack_size = 12 * 1024;
    pcfg.prio = 5;
    pcfg.pin_to_core = -1;
    esp_pthread_set_cfg(&pcfg);
    t->largest_internal = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    ESP_LOGI(TAG, "%s: encoder init, largest internal block %u B, free PSRAM %u B", t->name, (unsigned)t->largest_internal, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    esp_h264_err_t ret = esp_h264_enc_sw_new(&cfg, &enc);
    if (ESP_H264_ERR_OK == ret) {
        ret = esp_h264_enc_open(enc);
    }
    if (ESP_H264_ERR_OK != ret) {
        snprintf(t->error, sizeof(t->error), "encoder init failed: %d", ret);
        goto end;
    }
    update_min_heap(t);

    uint32_t pts = 0;
    start = esp_timer_get_time();
    while ((esp_timer_get_time() - start) < (TEST_SECONDS * 1000000LL)) {
        int64_t t0 = esp_timer_get_time();
        camera_fb_t *fb = esp_camera_fb_get();
        if (NULL == fb) {
            continue;
        }
        int64_t t1 = esp_timer_get_time();
        if (ESP_H264_RAW_FMT_I420 == t->format) {
            yuyv_to_i420(fb->buf, in_frame.raw_data.buffer, t->width, t->height);
        } else {
            memcpy(in_frame.raw_data.buffer, fb->buf, in_len);
        }
        esp_camera_fb_return(fb);
        int64_t t2 = esp_timer_get_time();

        in_frame.pts = pts;
        pts += 1000 / ENC_FPS;
        ret = esp_h264_enc_process(enc, &in_frame, &out_frame);
        int64_t t3 = esp_timer_get_time();
        if (ESP_H264_ERR_OK != ret) {
            snprintf(t->error, sizeof(t->error), "encoding failed: %d, frame %" PRIu32, ret, t->frames);
            break;
        }

        t->frames++;
        t->capture_us += (t1 - t0);
        t->convert_us += (t2 - t1);
        t->encode_us += (t3 - t2);
        if ((uint32_t)(t3 - t2) > t->encode_max_us) {
            t->encode_max_us = (uint32_t)(t3 - t2);
        }
        t->bytes += out_frame.length;
        if ((ESP_H264_FRAME_TYPE_IDR == out_frame.frame_type) || (ESP_H264_FRAME_TYPE_I == out_frame.frame_type)) {
            t->idr_frames++;
        }
        if ((t->capture_len + out_frame.length) <= CAPTURE_MAX) {
            memcpy(&t->capture[t->capture_len], out_frame.raw_data.buffer, out_frame.length);
            t->capture_len += out_frame.length;
        }
        t->time_us = esp_timer_get_time() - start;
        update_min_heap(t);
        /* the other tasks of the core (idle) */
        vTaskDelay(1);
    }
    t->time_us = esp_timer_get_time() - start;

end:
    if (NULL != enc) {
        esp_h264_enc_close(enc);
        esp_h264_enc_del(enc);
    }
    if (NULL != in_frame.raw_data.buffer) {
        esp_h264_free(in_frame.raw_data.buffer);
    }
    if (NULL != out_frame.raw_data.buffer) {
        esp_h264_free(out_frame.raw_data.buffer);
    }
    esp_camera_deinit();
    t->done = true;
}

static void test_task(void *arg)
{
    for (int i = 0; i < (int)TEST_COUNT; i++) {
        current_test = i;
        ESP_LOGI(TAG, "test %s", tests[i].name);
        run_test(&tests[i]);
        ESP_LOGI(TAG, "test %s: %" PRIu32 " frames in %.1f s", tests[i].name, tests[i].frames, tests[i].time_us / 1e6f);
    }
    current_test = TEST_COUNT;
    vTaskDelete(NULL);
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
    web_start();

    /* encoder on core 1, WiFi and web server on core 0 */
    xTaskCreatePinnedToCore(test_task, "test", 32 * 1024, NULL, 5, NULL, 1);

    while ((esp_timer_get_time() / 1000) < AUTO_REBOOT_MS) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "30 min: reboot to the previous firmware");
    esp_restart();
}
