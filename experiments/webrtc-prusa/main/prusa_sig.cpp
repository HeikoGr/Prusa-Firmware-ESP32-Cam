/*
 * Prusa Connect signaling for the WebRTC test: Socket.IO v4 over the websocket (TLS) to camera-signaling.prusa3d.com,
 * the events are protobuf messages (src/protobuf/prusa_cam.proto of the camera firmware, nanopb).
 *
 * - "camera_authentication" with the token and the fingerprint of the camera firmware (only read from the NVS)
 * - "trigger": get_status / get_features / get_protocol_information are answered, start_device_reboot restarts
 *   (= back to the previous firmware). Other settings are refused with "camera busy", nothing is saved
 * - "configuration": refused with "camera busy"
 * - "webrtc" REQUEST (browser / app): the camera answers with the OFFER (the full SDP in sdp.candidate, mid "0").
 *   ANSWER: SDP of the browser. CANDIDATE: trickled candidate of the browser ("a=candidate:..."). The candidates of the
 *   camera are in the SDP of the offer. webrtc_stream_status STOP ends the session
 *
 * The packets of Socket.IO (sio_packet.cpp) and the string callbacks (sio_pb.cpp) are the same files as in the camera firmware.
 * The token and the TURN credentials are never written to the log.
 */

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_websocket_client.h"
#include "esp_crt_bundle.h"

#include "sio_packet.h"
#include "sio_pb.h"
#include "app.h"

static const char *TAG = "prusa";

#define SIG_URI               "wss://camera-signaling.prusa3d.com:443/socket.io/?EIO=4&transport=websocket"
#define SIG_MSG_MAX           (32 * 1024)     /* largest received websocket message */
#define SIG_ENCODE_SIZE       (12 * 1024)     /* encoded protobuf: the offer SDP is about 1.5 KB */
#define SIG_SDP_MAX           8192
#define SIG_CANDIDATE_MAX     512
#define SIG_STUN_MAX          1     /* the Google STUN servers have the same address: one is enough, a missing answer costs 2 s */
#define SIG_REQUEST_ID_MAX    64
#define SIG_TOKEN_MAX         48
#define SIG_FINGERPRINT_MAX   96
#define SIG_AUTH_TIMEOUT_US   (15 * 1000000LL)
#define SIG_SEND_TIMEOUT      pdMS_TO_TICKS(5000)
#define SIG_FW_VERSION        "1.1.4"
#define SIG_HW_VERSION        "XIAO ESP32-S3 Sense cam"
#define SIG_CAMERA_NAME       "prusa-esp32cam"
#define SIG_PROTOBUF_VERSION  "4.6"
/* the feature list of the camera firmware (XIAO, v53) and WebRtc. The settings are refused during the test */
#define SIG_FEATURES          "[\"SocketCom\",\"PhotoResolution\",\"PhotoQuality\",\"RotationExif\",\"UploadInterval\",\"TimelapseEn\"," \
                              "\"TimelapseInterval\",\"RtspStream\",\"GetSnapshot\",\"WiFi\",\"FwVer\",\"HwVer\",\"CameraName\",\"MicroSd\"," \
                              "\"CameraReboot\",\"LogLevel\",\"McuTemp\",\"VideoQuality\",\"WebRtc\"]"

/* acknowledgment codes, socketio_comm.h */
#define ACK_OK                  0
#define ACK_DECODE_ERROR        4
#define ACK_UNSUPPORTED         102
#define ACK_BUSY                103

enum SigMsgType { SIG_MSG_TEXT, SIG_MSG_BIN, SIG_MSG_CONNECTED, SIG_MSG_DISCONNECTED };

struct SigMsg {
    SigMsgType type;
    size_t len;
    uint8_t data[];   /* len + 1 (NUL) */
};

static esp_websocket_client_handle_t ws;
static QueueHandle_t queue;
static char token[SIG_TOKEN_MAX];
static char fingerprint[SIG_FINGERPRINT_MAX];
static uint8_t *encode_buf;
static char *sdp_buf;                       /* offer / answer SDP */

/* receiving of the websocket message in parts (buffer_size of the client) */
static uint8_t *rx_buf;
static size_t rx_len;
static int rx_opcode;

/* state, only in the signaling task */
static bool ws_connected;
static bool authenticated;
static int32_t next_ack_id;
static int32_t auth_ack_id = -1;
static int64_t auth_sent;
static bool binary_pending;
static SioPacket pending_packet;
static char request_id[SIG_REQUEST_ID_MAX];          /* request id of the trigger (status) */
static char rtc_request_id[SIG_REQUEST_ID_MAX];      /* request id of the current WebRTC session */

/* statistics for /status */
static uint32_t st_connects, st_auth_ok, st_requests, st_offers, st_answers, st_candidates, st_candidates_failed, st_stops;
static char st_last[96] = "start";

static void set_last(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void set_last(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(st_last, sizeof(st_last), fmt, args);
    va_end(args);
}

/* ---------- websocket ---------- */

static void queue_msg(SigMsgType type, const uint8_t *data, size_t len)
{
    SigMsg *m = (SigMsg *)heap_caps_malloc(sizeof(SigMsg) + len + 1, MALLOC_CAP_SPIRAM);
    if (NULL == m) {
        ESP_LOGE(TAG, "no memory for the message (%u B)", (unsigned)len);
        return;
    }
    m->type = type;
    m->len = len;
    if (len > 0) {
        memcpy(m->data, data, len);
    }
    m->data[len] = 0;
    if (pdTRUE != xQueueSend(queue, &m, pdMS_TO_TICKS(1000))) {
        ESP_LOGE(TAG, "queue full, message lost");
        heap_caps_free(m);
    }
}

static void ws_event(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    esp_websocket_event_data_t *d = (esp_websocket_event_data_t *)event_data;
    switch (id) {
        case WEBSOCKET_EVENT_CONNECTED:
            rx_len = 0;
            queue_msg(SIG_MSG_CONNECTED, NULL, 0);
            break;
        case WEBSOCKET_EVENT_DISCONNECTED:
        case WEBSOCKET_EVENT_CLOSED:
            queue_msg(SIG_MSG_DISCONNECTED, NULL, 0);
            break;
        case WEBSOCKET_EVENT_ERROR:
            ESP_LOGW(TAG, "websocket error");
            break;
        case WEBSOCKET_EVENT_DATA:
            if ((0x1 != d->op_code) && (0x2 != d->op_code) && (0x0 != d->op_code)) {
                break;   /* ping, pong, close: handled by the client */
            }
            if (0x0 == d->op_code) {
                ESP_LOGW(TAG, "fragmented websocket message is not supported");
                break;
            }
            if ((d->payload_len > SIG_MSG_MAX) || ((size_t)(d->payload_offset + d->data_len) > (size_t)d->payload_len)) {
                ESP_LOGW(TAG, "message too long: %d B", d->payload_len);
                break;
            }
            if (0 == d->payload_offset) {
                rx_len = 0;
                rx_opcode = d->op_code;
            }
            if ((size_t)d->payload_offset != rx_len) {
                break;   /* a missed part */
            }
            if (d->data_len > 0) {
                memcpy(&rx_buf[rx_len], d->data_ptr, d->data_len);
                rx_len += d->data_len;
            }
            if (rx_len == (size_t)d->payload_len) {
                queue_msg((0x1 == rx_opcode) ? SIG_MSG_TEXT : SIG_MSG_BIN, rx_buf, rx_len);
                rx_len = 0;
            }
            break;
        default:
            break;
    }
}

static bool send_text(const char *text)
{
    int len = (int)strlen(text);
    return esp_websocket_client_send_text(ws, text, len, SIG_SEND_TIMEOUT) == len;
}

/* binary event with the acknowledgment: "451-<id>[\"event\",{placeholder}]" + binary frame */
static int32_t send_event(const char *event, const pb_msgdesc_t *fields, const void *msg)
{
    pb_ostream_t stream = pb_ostream_from_buffer(encode_buf, SIG_ENCODE_SIZE);
    if (!pb_encode(&stream, fields, msg)) {
        ESP_LOGE(TAG, "encoding of %s failed: %s", event, PB_GET_ERROR(&stream));
        return -1;
    }
    char header[96];
    int32_t ack_id = next_ack_id;
    size_t header_len = SioBuildBinaryEventHeader(header, sizeof(header), event, ack_id);
    if ((0 == header_len) || !send_text(header) ||
        (esp_websocket_client_send_bin(ws, (const char *)encode_buf, (int)stream.bytes_written, SIG_SEND_TIMEOUT) != (int)stream.bytes_written)) {
        ESP_LOGE(TAG, "sending of %s failed", event);
        return -1;
    }
    next_ack_id = (next_ack_id + 1) % 1000000;
    ESP_LOGI(TAG, "sent %s, id %" PRId32 ", %u B", event, ack_id, (unsigned)stream.bytes_written);
    return ack_id;
}

static void send_ack(const SioPacket *p, int32_t code)
{
    if (p->AckId < 0) {
        return;
    }
    char ack[40];
    size_t len = SioBuildAck(ack, sizeof(ack), p->AckId, code);
    if (len > 0) {
        send_text(ack);
    }
}

/* ---------- messages of the camera ---------- */

static void send_authentication(void)
{
    camera_protocol_CameraAuthentication msg = camera_protocol_CameraAuthentication_init_zero;
    SioPbSetEncodeString(&msg.camera_token, token);
    SioPbSetEncodeString(&msg.fingerprint, fingerprint);
    auth_ack_id = send_event("camera_authentication", camera_protocol_CameraAuthentication_fields, &msg);
    auth_sent = esp_timer_get_time();
}

static bool send_features(void)
{
    camera_protocol_CameraFeatures msg = camera_protocol_CameraFeatures_init_zero;
    SioPbSetEncodeString(&msg.camera_token, token);
    SioPbSetEncodeString(&msg.fingerprint, fingerprint);
    SioPbSetEncodeString(&msg.fw_version, SIG_FW_VERSION);
    SioPbSetEncodeString(&msg.hw_version, SIG_HW_VERSION);
    SioPbSetEncodeString(&msg.protobuf_schema_version, SIG_PROTOBUF_VERSION);
    SioPbSetEncodeString(&msg.features, SIG_FEATURES);
    return send_event("features", camera_protocol_CameraFeatures_fields, &msg) >= 0;
}

static bool send_protocol_info(void)
{
    camera_protocol_ProtocolInfo msg = camera_protocol_ProtocolInfo_init_zero;
    SioPbSetEncodeString(&msg.protobuf_schema_version, SIG_PROTOBUF_VERSION);
    SioPbSetEncodeString(&msg.camera_token, token);
    SioPbSetEncodeString(&msg.request_id, request_id);
    SioPbSetEncodeString(&msg.fingerprint, fingerprint);
    return send_event("protobuf_version", camera_protocol_ProtocolInfo_fields, &msg) >= 0;
}

/* short status: WiFi, versions, WebRTC on and running, video SD, uptime */
static bool send_status(void)
{
    char uptime[48];
    uint64_t up = (uint64_t)(esp_timer_get_time() / 1000000LL);
    snprintf(uptime, sizeof(uptime), "%" PRIu64 "d %02" PRIu64 ":%02" PRIu64 ":%02" PRIu64, up / 86400, (up / 3600) % 24, (up / 60) % 60, up % 60);

    camera_protocol_CameraToServer msg = camera_protocol_CameraToServer_init_zero;
    SioPbSetEncodeString(&msg.camera_token, token);
    SioPbSetEncodeString(&msg.request_id, request_id);
    msg.has_network = true;
    msg.network.has_wifi = true;
    SioPbSetEncodeString(&msg.network.wifi.mac, app_mac());
    SioPbSetEncodeString(&msg.network.wifi.ipv4, app_ip());
    msg.network.wifi.signal_quality = app_wifi_percent();
    msg.has_system = true;
    SioPbSetEncodeString(&msg.system.fw_version, SIG_FW_VERSION);
    SioPbSetEncodeString(&msg.system.hw_version, SIG_HW_VERSION);
    SioPbSetEncodeString(&msg.system.camera_name, SIG_CAMERA_NAME);
    msg.system.has_webrtc = true;
    msg.system.webrtc.mode = camera_protocol_WebrtcMode_WEBRTC_MODE_ON;
    msg.system.webrtc.status = camera_protocol_BooleanState_ENABLE;
    msg.has_video = true;
    msg.video.quality = camera_protocol_VideoQuality_VIDEO_QUALITY_SD;
    msg.has_camera_status = true;
    msg.camera_status.uptime_raw = up;
    SioPbSetEncodeString(&msg.camera_status.uptime, uptime);
    return send_event("status", camera_protocol_CameraToServer_fields, &msg) >= 0;
}

static bool send_offer(const char *sdp)
{
    camera_protocol_WebRtc msg = camera_protocol_WebRtc_init_zero;
    SioPbSetEncodeString(&msg.camera_token, token);
    SioPbSetEncodeString(&msg.request_id, rtc_request_id);
    SioPbSetEncodeString(&msg.fingerprint, fingerprint);
    msg.has_sdp = true;
    SioPbSetEncodeString(&msg.sdp.candidate, sdp);
    SioPbSetEncodeString(&msg.sdp.mid, "0");
    msg.message_type = camera_protocol_WebRtcMsgType_WEBRTC_MSG_TYPE_OFFER;
    msg.client_type = camera_protocol_WebRtcClientType_WEBRTC_CLIENT_TYPE_CAMERA;
    return send_event("webrtc", camera_protocol_WebRtc_fields, &msg) >= 0;
}

/* ---------- events of the server ---------- */

static void handle_trigger(const SioPacket *p, const uint8_t *data, size_t len)
{
    camera_protocol_CameraTrigger msg = camera_protocol_CameraTrigger_init_zero;
    SioPbStringBuffer rid = { request_id, sizeof(request_id) };
    request_id[0] = '\0';
    SioPbSetDecodeString(&msg.request_id, &rid);
    pb_istream_t stream = pb_istream_from_buffer(data, len);
    if (!pb_decode(&stream, camera_protocol_CameraTrigger_fields, &msg)) {
        ESP_LOGW(TAG, "trigger: decoding failed: %s", PB_GET_ERROR(&stream));
        send_ack(p, ACK_DECODE_ERROR);
        return;
    }

    bool handled = false;
    bool failed = false;
    if (camera_protocol_BooleanState_ENABLE == msg.get_status) {
        handled = true;
        failed |= !send_status();
    }
    if (camera_protocol_BooleanState_ENABLE == msg.get_features) {
        handled = true;
        failed |= !send_features();
    }
    if (camera_protocol_BooleanState_ENABLE == msg.get_protocol_information) {
        handled = true;
        failed |= !send_protocol_info();
    }
    bool reboot = (camera_protocol_BooleanState_ENABLE == msg.start_device_reboot);
    bool settings = (camera_protocol_BooleanState_INVALID != msg.set_timelapse_enable) || (camera_protocol_BooleanState_INVALID != msg.set_snapshot_enable) ||
                    (camera_protocol_BooleanState_INVALID != msg.start_rtsp_server) || (camera_protocol_BooleanState_ENABLE == msg.get_snapshot);
    ESP_LOGI(TAG, "trigger: status %d, features %d, protocol %d, reboot %d, other settings %d", msg.get_status, msg.get_features,
             msg.get_protocol_information, reboot, settings);

    if (reboot) {
        send_ack(p, ACK_OK);
        set_last("trigger reboot");
        ESP_LOGW(TAG, "reboot from Prusa Connect: back to the previous firmware");
        vTaskDelay(pdMS_TO_TICKS(500));
        esp_restart();
    } else if (settings) {
        send_ack(p, ACK_BUSY);
    } else if (!handled) {
        send_ack(p, ACK_UNSUPPORTED);
    } else {
        send_ack(p, failed ? 1000 : ACK_OK);
    }
    request_id[0] = '\0';
}

/* the ICE servers of the request: only the STUN endpoints are used */
struct IceDecode {
    app_ice_server_t *servers;
    int count;
    int turn;
};

static bool decode_endpoint(pb_istream_t *stream, const pb_field_t *field, void **arg)
{
    IceDecode *ice = (IceDecode *)(*arg);
    char address[64] = "";
    SioPbStringBuffer addr_buf = { address, sizeof(address) };
    camera_protocol_IceEndpoint ep = camera_protocol_IceEndpoint_init_zero;
    SioPbSetDecodeStringTrunc(&ep.address, &addr_buf);
    if (!pb_decode(stream, camera_protocol_IceEndpoint_fields, &ep)) {
        return false;
    }
    if (camera_protocol_SchemeType_SCHEME_TYPE_STUN == ep.scheme_type) {
        /* 5349 is the TLS port (STUN over TLS): no answer over UDP, 2 s waiting time each in libpeer (SIG_STUN_MAX) */
        if ((ice->count < SIG_STUN_MAX) && ('\0' != address[0]) && (ep.port > 0) && (5349 != ep.port) &&
            (camera_protocol_TransportProtocol_TRANSPORT_PROTOCOL_TCP != ep.transport_protocol) &&
            (camera_protocol_TransportProtocol_TRANSPORT_PROTOCOL_TLS != ep.transport_protocol)) {
            snprintf(ice->servers[ice->count].urls, APP_ICE_URL_MAX, "stun:%s:%" PRIu32, address, ep.port);
            ESP_LOGI(TAG, "ICE: %s", ice->servers[ice->count].urls);
            ice->count++;
        }
    } else {
        ice->turn++;
        ESP_LOGI(TAG, "ICE: TURN %s:%" PRIu32 " transport %d (not used by the camera)", address, ep.port, (int)ep.transport_protocol);
    }
    return true;
}

static bool decode_ice_server(pb_istream_t *stream, const pb_field_t *field, void **arg)
{
    /* username and credential are not decoded: the camera does not use TURN */
    camera_protocol_IceServer srv = camera_protocol_IceServer_init_zero;
    srv.endpoints.funcs.decode = decode_endpoint;
    srv.endpoints.arg = *arg;
    return pb_decode(stream, camera_protocol_IceServer_fields, &srv);
}

static void handle_webrtc(const SioPacket *p, const uint8_t *data, size_t len)
{
    static char rid[SIG_REQUEST_ID_MAX];
    static app_ice_server_t servers[APP_ICE_SERVERS_MAX];
    IceDecode ice = { servers, 0, 0 };

    camera_protocol_WebRtc msg = camera_protocol_WebRtc_init_zero;
    SioPbStringBuffer rid_buf = { rid, sizeof(rid) };
    SioPbStringBuffer sdp = { sdp_buf, SIG_SDP_MAX };
    rid[0] = '\0';
    sdp_buf[0] = '\0';
    SioPbSetDecodeString(&msg.request_id, &rid_buf);
    SioPbSetDecodeString(&msg.sdp.candidate, &sdp);
    msg.ice_configuration.ice_servers.funcs.decode = decode_ice_server;
    msg.ice_configuration.ice_servers.arg = &ice;
    pb_istream_t stream = pb_istream_from_buffer(data, len);
    if (!pb_decode(&stream, camera_protocol_WebRtc_fields, &msg)) {
        ESP_LOGW(TAG, "webrtc: decoding failed: %s", PB_GET_ERROR(&stream));
        send_ack(p, ACK_DECODE_ERROR);
        return;
    }
    send_ack(p, ACK_OK);

    char rid_short[12];
    snprintf(rid_short, sizeof(rid_short), "%.8s", rid);
    bool current = ('\0' != rid[0]) && (0 == strcmp(rid, rtc_request_id));

    if (camera_protocol_WebRtcStreamStatus_WEBRTC_STREAM_STATUS_STOP == msg.webrtc_stream_status) {
        ESP_LOGI(TAG, "webrtc: STOP (request %s)", rid_short);
        st_stops++;
        set_last("STOP %s", rid_short);
        rtc_request_id[0] = '\0';
        app_webrtc_hangup();
        return;
    }

    switch (msg.message_type) {
        case camera_protocol_WebRtcMsgType_WEBRTC_MSG_TYPE_REQUEST: {
            st_requests++;
            ESP_LOGI(TAG, "webrtc: REQUEST %s, client %d, policy %d, %d STUN, %d TURN endpoints, video quality %d fps %" PRIu32 " ttl %" PRIu32,
                     rid_short, (int)msg.client_type, (int)msg.ice_configuration.ice_transport_policy, ice.count, ice.turn,
                     (int)msg.video_settings.video_quality, msg.video_settings.video_fps, msg.video_settings.ttl);
            if ('\0' == rid[0]) {
                ESP_LOGW(TAG, "webrtc: REQUEST without request id");
                break;
            }
            strlcpy(rtc_request_id, rid, sizeof(rtc_request_id));
            int64_t t0 = esp_timer_get_time();
            if (0 != app_webrtc_offer(servers, ice.count, sdp_buf, SIG_SDP_MAX)) {
                ESP_LOGE(TAG, "webrtc: offer failed");
                set_last("offer failed %s", rid_short);
                rtc_request_id[0] = '\0';
                break;
            }
            ESP_LOGI(TAG, "webrtc: offer %u B in %" PRId64 " ms", (unsigned)strlen(sdp_buf), (esp_timer_get_time() - t0) / 1000);
            /* the request may have been replaced or stopped meanwhile: the queue is processed after the offer */
            if (send_offer(sdp_buf)) {
                st_offers++;
                set_last("OFFER %s", rid_short);
            }
            break;
        }
        case camera_protocol_WebRtcMsgType_WEBRTC_MSG_TYPE_ANSWER:
            ESP_LOGI(TAG, "webrtc: ANSWER %s, %u B%s", rid_short, (unsigned)strlen(sdp_buf), current ? "" : " (not the current request, ignored)");
            if (current && ('\0' != sdp_buf[0])) {
                st_answers++;
                set_last("ANSWER %s", rid_short);
                if (0 != app_webrtc_answer(sdp_buf)) {
                    ESP_LOGE(TAG, "webrtc: answer not set");
                }
            }
            break;
        case camera_protocol_WebRtcMsgType_WEBRTC_MSG_TYPE_CANDIDATE: {
            /* "a=candidate:<foundation> <component> <transport> <priority> <address> <port> typ <type> ..." */
            const char *typ = strstr(sdp_buf, " typ ");
            char type[8] = "?";
            if (NULL != typ) {
                snprintf(type, sizeof(type), "%.6s", typ + 5);
                char *sp = strchr(type, ' ');
                if (NULL != sp) {
                    *sp = '\0';
                }
            }
            bool udp = (NULL != strstr(sdp_buf, " udp ")) || (NULL != strstr(sdp_buf, " UDP "));
            if (current && ('\0' != sdp_buf[0]) && udp && (strlen(sdp_buf) < SIG_CANDIDATE_MAX)) {
                char cand[SIG_CANDIDATE_MAX + 4];
                if (0 == strncmp(sdp_buf, "a=", 2)) {
                    strlcpy(cand, sdp_buf, sizeof(cand));
                } else {
                    snprintf(cand, sizeof(cand), "a=%s", sdp_buf);
                }
                int ret = app_webrtc_candidate(cand);
                if (0 == ret) {
                    st_candidates++;
                } else {
                    st_candidates_failed++;
                }
                ESP_LOGI(TAG, "webrtc: CANDIDATE %s %s: %s", rid_short, type, (0 == ret) ? "added" : "not usable");
            } else {
                ESP_LOGI(TAG, "webrtc: CANDIDATE %s %s %s skipped", rid_short, type, udp ? "" : "(not UDP)");
            }
            break;
        }
        default:
            ESP_LOGI(TAG, "webrtc: message type %d, request %s, ignored", (int)msg.message_type, rid_short);
            break;
    }
}

static void handle_event(const SioPacket *p, const uint8_t *data, size_t len)
{
    ESP_LOGI(TAG, "event %s, id %" PRId64 ", %u B", p->Event, p->AckId, (unsigned)len);
    if (NULL == data) {
        send_ack(p, ACK_UNSUPPORTED);
    } else if (0 == strcmp(p->Event, "trigger")) {
        handle_trigger(p, data, len);
    } else if (0 == strcmp(p->Event, "webrtc")) {
        handle_webrtc(p, data, len);
    } else if (0 == strcmp(p->Event, "configuration")) {
        /* nothing is saved by the test firmware */
        send_ack(p, ACK_BUSY);
    } else {
        send_ack(p, ACK_UNSUPPORTED);
    }
}

static void handle_text(const char *text, size_t len)
{
    switch (text[0]) {
        case '0':   /* Engine.IO open */
            send_text("40");
            break;
        case '2':   /* Engine.IO ping */
            send_text("3");
            break;
        case '1':
            ESP_LOGW(TAG, "Engine.IO close");
            break;
        case '4': {
            SioPacket p;
            if (!SioParseMessage(text, len, &p)) {
                ESP_LOGW(TAG, "unknown packet: %.40s", text);
                break;
            }
            binary_pending = false;
            switch (p.Type) {
                case SioPacket_Connect:
                    ESP_LOGI(TAG, "Socket.IO connected, authentication");
                    send_authentication();
                    break;
                case SioPacket_ConnectError:
                case SioPacket_Disconnect:
                    ESP_LOGW(TAG, "Socket.IO: %s", (SioPacket_ConnectError == p.Type) ? "connection refused" : "disconnected by the server");
                    set_last("Socket.IO refused/disconnected");
                    break;
                case SioPacket_Ack:
                    if ((auth_ack_id >= 0) && (p.AckId == auth_ack_id)) {
                        auth_ack_id = -1;
                        if (ACK_OK == p.AckCode) {
                            authenticated = true;
                            st_auth_ok++;
                            set_last("authenticated");
                            ESP_LOGI(TAG, "authenticated");
                            send_features();
                            send_status();
                        } else {
                            set_last("authentication failed, code %" PRId32, p.AckCode);
                            ESP_LOGE(TAG, "authentication failed, code %" PRId32, p.AckCode);
                        }
                    } else if (ACK_OK != p.AckCode) {
                        ESP_LOGW(TAG, "ack %" PRId64 ": code %" PRId32, p.AckId, p.AckCode);
                    }
                    break;
                case SioPacket_Event:
                    handle_event(&p, NULL, 0);
                    break;
                case SioPacket_BinaryEvent:
                    if (1 == p.Attachments) {
                        pending_packet = p;
                        binary_pending = true;
                    } else {
                        handle_event(&p, NULL, 0);
                    }
                    break;
                default:
                    break;
            }
            break;
        }
        default:
            break;
    }
}

static void sig_task(void *arg)
{
    for (;;) {
        SigMsg *m = NULL;
        if (pdTRUE == xQueueReceive(queue, &m, pdMS_TO_TICKS(1000))) {
            switch (m->type) {
                case SIG_MSG_CONNECTED:
                    ESP_LOGI(TAG, "websocket connected");
                    ws_connected = true;
                    authenticated = false;
                    binary_pending = false;
                    auth_ack_id = -1;
                    st_connects++;
                    break;
                case SIG_MSG_DISCONNECTED:
                    if (ws_connected) {
                        ESP_LOGW(TAG, "websocket disconnected");
                        set_last("disconnected");
                    }
                    ws_connected = false;
                    authenticated = false;
                    binary_pending = false;
                    auth_ack_id = -1;
                    break;
                case SIG_MSG_TEXT:
                    handle_text((const char *)m->data, m->len);
                    break;
                case SIG_MSG_BIN:
                    if (binary_pending) {
                        binary_pending = false;
                        handle_event(&pending_packet, m->data, m->len);
                    } else {
                        ESP_LOGW(TAG, "binary data without event, %u B", (unsigned)m->len);
                    }
                    break;
            }
            heap_caps_free(m);
        }

        if ((auth_ack_id >= 0) && ((esp_timer_get_time() - auth_sent) > SIG_AUTH_TIMEOUT_US)) {
            ESP_LOGE(TAG, "authentication: no acknowledgment");
            set_last("authentication timeout");
            auth_ack_id = -1;
        }
    }
}

extern "C" void sig_start(const char *i_token, const char *i_fingerprint)
{
    strlcpy(token, i_token, sizeof(token));
    strlcpy(fingerprint, i_fingerprint, sizeof(fingerprint));
    encode_buf = (uint8_t *)heap_caps_malloc(SIG_ENCODE_SIZE, MALLOC_CAP_SPIRAM);
    sdp_buf = (char *)heap_caps_malloc(SIG_SDP_MAX, MALLOC_CAP_SPIRAM);
    rx_buf = (uint8_t *)heap_caps_malloc(SIG_MSG_MAX, MALLOC_CAP_SPIRAM);
    queue = xQueueCreate(16, sizeof(SigMsg *));
    if ((NULL == encode_buf) || (NULL == sdp_buf) || (NULL == rx_buf) || (NULL == queue)) {
        ESP_LOGE(TAG, "no memory for the signaling");
        return;
    }

    char masked[16];
    app_mask(token, masked, sizeof(masked));
    ESP_LOGI(TAG, "Prusa Connect signaling, token %s", masked);

    esp_websocket_client_config_t cfg = {};
    cfg.uri = SIG_URI;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.buffer_size = 2048;
    cfg.task_stack = 6144;
    cfg.task_prio = 5;
    cfg.reconnect_timeout_ms = 10000;
    cfg.network_timeout_ms = 10000;
    cfg.ping_interval_sec = 20;
    ws = esp_websocket_client_init(&cfg);
    if (NULL == ws) {
        ESP_LOGE(TAG, "websocket init failed");
        return;
    }
    esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, ws_event, NULL);
    if (pdPASS != xTaskCreatePinnedToCore(sig_task, "signaling", 8192, NULL, 5, NULL, 0)) {
        ESP_LOGE(TAG, "signaling task not created");
        return;
    }
    esp_websocket_client_start(ws);
}

extern "C" void sig_status_json(char *buf, size_t size)
{
    snprintf(buf, size,
             "\"prusa\":{\"connected\":%s,\"authenticated\":%s,\"connects\":%" PRIu32 ",\"auth_ok\":%" PRIu32 ",\"requests\":%" PRIu32 ",\"offers\":%" PRIu32
             ",\"answers\":%" PRIu32 ",\"candidates\":%" PRIu32 ",\"candidates_failed\":%" PRIu32 ",\"stops\":%" PRIu32 ",\"last\":\"%s\"}",
             ws_connected ? "true" : "false", authenticated ? "true" : "false", st_connects, st_auth_ok, st_requests, st_offers, st_answers,
             st_candidates, st_candidates_failed, st_stops, st_last);
}
