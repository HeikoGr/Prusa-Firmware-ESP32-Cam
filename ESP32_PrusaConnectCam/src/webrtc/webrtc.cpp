/**
   @file webrtc.cpp

   @brief Live video over WebRTC, see webrtc.h. Tested before in experiments/webrtc-prusa (ESP-IDF test firmware).

   Two tasks, created with the first session (32 KB internal RAM):
   - "WebRtcPeer" (core 0): the peer connection of libpeer. Offer (key, STUN), ICE checks, DTLS handshake, RTCP, keepalive.
     The signaling functions give it the commands and wait for the result
   - "WebRtcVideo" (core 1, low priority): switches the camera to the live video (YUV) when a session starts and back after it,
     encodes the frames (H.264) and sends them during the connection

   @bug: no know bug
*/

#include "webrtc.h"

#if (true == WEBRTC_ENABLE)

#include <Arduino.h>
#include <stdarg.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_h264_enc_single_sw.h"
extern "C" {
#include "esp_h264_alloc.h"
}
#include "peer.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "esp_random.h"
extern "C" {
#include "address.h"
#include "ports.h"
}

#include "../logging/log.h"
#include "../camera/camera.h"

#define WEBRTC_STUN_URL_LEN      96     ///< "stun:host:port" incl. NUL
#define WEBRTC_CMD_TIMEOUT       30000  ///< maximum time of one command of the peer task [ms]
#define WEBRTC_PEER_STACK        16384  ///< stack of the peer task: libpeer (STUN, DTLS) [B]
#define WEBRTC_VIDEO_STACK       16384  ///< stack of the video task: encoder [B]

enum WebRtcCmd_enum {
  WebRtcCmd_None = 0,
  WebRtcCmd_Offer,      ///< new peer connection, offer to SdpBuf
  WebRtcCmd_Answer,     ///< answer of the browser in SdpBuf
  WebRtcCmd_Candidate,  ///< trickled candidate of the browser in CandidateBuf
  WebRtcCmd_Hangup,     ///< end the session
};

static bool Started = false;
static PeerConnection *Pc = NULL;               ///< protected by PcMutex
static SemaphoreHandle_t PcMutex = NULL;
static SemaphoreHandle_t CmdMutex = NULL;       ///< one command at a time
static SemaphoreHandle_t CmdDone = NULL;
static volatile WebRtcCmd_enum Cmd = WebRtcCmd_None;
static volatile bool CmdResult = false;
static char *SdpBuf = NULL;                     ///< WEBRTC_SDP_MAX_LEN, PSRAM
static char CandidateBuf[WEBRTC_CANDIDATE_MAX_LEN];
static char StunUrls[WEBRTC_STUN_SERVERS_MAX][WEBRTC_STUN_URL_LEN];
static char TurnUrl[WEBRTC_STUN_URL_LEN];       ///< "turn:host:port", empty = no TURN relay
static char LocalCandidateBuf[WEBRTC_CANDIDATE_MAX_LEN];  ///< new candidate of the camera (own relay as a fallback) for the signaling
static volatile bool LocalCandidateReady = false;
static char TurnUser[128];
static char TurnPass[128];
static int StunCount = 0;
static volatile PeerConnectionState PcState = PEER_CONNECTION_CLOSED;
static volatile uint32_t OfferMillis = 0;
static volatile int64_t ConnectedSince = 0;
static volatile bool HangupRequest = false;     ///< from the video task: the camera can not start the live video
static volatile bool LivePrepare = false;       ///< a request arrived: the camera switches to the live video at once, in parallel with the offer and ICE

/* statistics of the current session */
static volatile uint32_t Sessions = 0;
static volatile uint32_t StFrames = 0;
static volatile uint64_t StEncodeUs = 0;
static volatile uint32_t StSendErrors = 0;
static volatile float StFps = 0;
static volatile float StKbps = 0;

/**
 * @brief Log of libpeer (LOG_REDIRECT), INFO only at the log level verbose
 */
extern "C" void peer_log(char *level_tag, const char *file_name, int line_number, const char *fmt, ...) {
  char line[160];
  va_list args;
  va_start(args, fmt);
  vsnprintf(line, sizeof(line), fmt, args);
  va_end(args);
  const char *file = strrchr(file_name, '/');
  file = (NULL != file) ? (file + 1) : file_name;
  const bool warn = (0 == strcmp(level_tag, "ERROR")) || (0 == strcmp(level_tag, "WARN"));
  if ((true == warn) || (SystemLog.GetLogLevel() >= LogLevel_Verbose)) {
    SystemLog.AddEvent(warn ? LogLevel_Warning : LogLevel_Verbose, "WebRTC: " + String(file) + ":" + String(line_number) + " " + String(line));
  }
}

static bool WebRtc_SessionWanted(PeerConnectionState i_state) {
  return (PEER_CONNECTION_NEW == i_state) || (PEER_CONNECTION_CHECKING == i_state) || (PEER_CONNECTION_CONNECTED == i_state);
}

static void WebRtc_OnStateChange(PeerConnectionState i_state, void *i_user) {
  SystemLog.AddEvent(LogLevel_Info, F("WebRTC: peer connection "), String(peer_connection_state_to_string(i_state)));
  if ((PEER_CONNECTION_CONNECTED == i_state) && (PEER_CONNECTION_CONNECTED != PcState)) {
    ConnectedSince = esp_timer_get_time();
    StFrames = 0;
    StEncodeUs = 0;
    StSendErrors = 0;
  }
  PcState = i_state;
}

static void WebRtc_OnRequestKeyframe(void *i_user) {
  /* the GOP has an IDR frame every second */
}

/**
 * @brief Destroy the peer connection. Call with PcMutex taken
 */
static void WebRtc_Destroy() {
  if (NULL != Pc) {
    peer_connection_destroy(Pc);
    Pc = NULL;
  }
  PcState = PEER_CONNECTION_CLOSED;
}

static void WebRtc_TaskPeer(void *pvParameters) {
  for (;;) {
    const WebRtcCmd_enum c = Cmd;
    if (WebRtcCmd_Offer == c) {
      const uint32_t start = millis();
      xSemaphoreTake(PcMutex, portMAX_DELAY);
      WebRtc_Destroy();
      PcState = PEER_CONNECTION_NEW;
      PeerConfiguration config = {};
      config.audio_codec = CODEC_NONE;
      config.video_codec = CODEC_H264;
      config.datachannel = DATA_CHANNEL_NONE;
      config.on_request_keyframe = WebRtc_OnRequestKeyframe;
      /* TURN first: its Allocate answer gives the srflx address too, the STUN request is skipped then */
      int n = 0;
      LocalCandidateReady = false;
      if ((true == WEBRTC_TURN_ENABLE) && ('\0' != TurnUrl[0])) {
        config.ice_servers[n].urls = TurnUrl;
        config.ice_servers[n].username = TurnUser;
        config.ice_servers[n].credential = TurnPass;
        n++;
      }
      for (int i = 0; (i < StunCount) && (n < 5); i++) {
        config.ice_servers[n++].urls = StunUrls[i];
      }
      CmdResult = false;
      Pc = peer_connection_create(&config);
      if (NULL != Pc) {
        peer_connection_oniceconnectionstatechange(Pc, WebRtc_OnStateChange);
        const char *offer = peer_connection_create_offer(Pc);
        /* own relay only when the viewer gets none (Prusa: the same TURN credentials for the camera and the app) */
        if ((false == WEBRTC_TURN_ENABLE) && (true == WEBRTC_TURN_FALLBACK) && ('\0' != TurnUrl[0])) {
          peer_connection_set_turn_fallback(Pc, TurnUrl, TurnUser, TurnPass);
        }
        if ((NULL != offer) && (strlen(offer) < WEBRTC_SDP_MAX_LEN)) {
          strlcpy(SdpBuf, offer, WEBRTC_SDP_MAX_LEN);
          CmdResult = true;
          Sessions++;
          OfferMillis = millis();
        }
      }
      if (false == CmdResult) {
        WebRtc_Destroy();
      }
      xSemaphoreGive(PcMutex);
      SystemLog.AddEvent(LogLevel_Info, "WebRTC: offer " + String((true == CmdResult) ? "created" : "failed") + " in " + String(millis() - start) + " ms, free internal RAM: " +
                                          String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " B");
      LivePrepare = false;
      Cmd = WebRtcCmd_None;
      xSemaphoreGive(CmdDone);

    } else if (WebRtcCmd_Answer == c) {
      xSemaphoreTake(PcMutex, portMAX_DELAY);
      CmdResult = false;
      if (NULL != Pc) {
        peer_connection_set_remote_description(Pc, SdpBuf, SDP_TYPE_ANSWER);
        CmdResult = true;
      }
      xSemaphoreGive(PcMutex);
      Cmd = WebRtcCmd_None;
      xSemaphoreGive(CmdDone);

    } else if (WebRtcCmd_Candidate == c) {
      xSemaphoreTake(PcMutex, portMAX_DELAY);
      CmdResult = (NULL != Pc) && (0 == peer_connection_add_ice_candidate(Pc, CandidateBuf));
      xSemaphoreGive(PcMutex);
      Cmd = WebRtcCmd_None;
      xSemaphoreGive(CmdDone);

    } else if (WebRtcCmd_Hangup == c) {
      xSemaphoreTake(PcMutex, portMAX_DELAY);
      WebRtc_Destroy();
      xSemaphoreGive(PcMutex);
      CmdResult = true;
      Cmd = WebRtcCmd_None;
      xSemaphoreGive(CmdDone);
    }

    xSemaphoreTake(PcMutex, portMAX_DELAY);
    bool active = (NULL != Pc);
    if (true == active) {
      peer_connection_loop(Pc);
      /* new candidate of the camera (own relay): to the signaling (Socket.IO task) */
      if ((false == LocalCandidateReady) && (1 == peer_connection_take_local_candidate(Pc, LocalCandidateBuf, sizeof(LocalCandidateBuf)))) {
        LocalCandidateReady = true;
      }
      const PeerConnectionState state = PcState;
      if (true == HangupRequest) {
        SystemLog.AddEvent(LogLevel_Warning, F("WebRTC: session ended, the camera can not start the live video"));
        WebRtc_Destroy();
      } else if (false == WebRtc_SessionWanted(state)) {
        /* closed (e.g. keepalive timeout: the viewer has closed the live view), failed or disconnected: free the memory and the sockets */
        SystemLog.AddEvent(LogLevel_Info, F("WebRTC: session ended: "), String(peer_connection_state_to_string(state)));
        WebRtc_Destroy();
      } else if ((PEER_CONNECTION_CONNECTED != state) && ((millis() - OfferMillis) > WEBRTC_CONNECT_TIMEOUT)) {
        SystemLog.AddEvent(LogLevel_Warning, F("WebRTC: no connection, session ended. State: "), String(peer_connection_state_to_string(state)));
        WebRtc_Destroy();
      }
      HangupRequest = false;
    }
    xSemaphoreGive(PcMutex);
    vTaskDelay((true == active) ? 1 : pdMS_TO_TICKS(20));
  }
}

static void WebRtc_TaskVideo(void *pvParameters) {
  esp_h264_enc_handle_t enc = NULL;
  esp_h264_enc_in_frame_t in_frame = {};
  esp_h264_enc_out_frame_t out_frame = {};
  const uint32_t in_len = (WEBRTC_VIDEO_WIDTH * WEBRTC_VIDEO_HEIGHT * 3) / 2;
  in_frame.raw_data.buffer = (uint8_t *)esp_h264_aligned_calloc(16, 1, in_len, &in_frame.raw_data.len, MALLOC_CAP_SPIRAM);
  out_frame.raw_data.buffer = (uint8_t *)esp_h264_aligned_calloc(16, 1, WEBRTC_VIDEO_WIDTH * WEBRTC_VIDEO_HEIGHT, &out_frame.raw_data.len, MALLOC_CAP_SPIRAM);
  if ((NULL == in_frame.raw_data.buffer) || (NULL == out_frame.raw_data.buffer)) {
    SystemLog.AddEvent(LogLevel_Error, F("WebRTC: no memory for the video buffers"));
    vTaskDelete(NULL);
    return;
  }
  /* one thread (more threads lose memory), one slice, the YUV cache in the PSRAM */
  esp_h264_enc_sw_tune.threads = 1;
  esp_h264_enc_sw_tune.slices = 1;
  esp_h264_enc_sw_tune.adaptive_quant = true;
  esp_h264_enc_sw_tune.yuv_cache_internal = false;

  const int64_t frame_us = 1000000 / WEBRTC_VIDEO_FPS;
  int64_t next = 0;
  int64_t stat_start = 0;
  uint32_t stat_frames = 0;
  uint64_t stat_bytes = 0;
  bool camera_failed = false;

  for (;;) {
    const bool prepare = LivePrepare;
    const PeerConnectionState state = PcState;
    const bool wanted = (true == prepare) || WebRtc_SessionWanted(state);

    /* the camera follows the session: YUV from the offer on (the switch takes about 1 s, in parallel with ICE and DTLS) */
    if ((false == wanted) || (true == camera_failed)) {
      if (NULL != enc) {
        esp_h264_enc_close(enc);
        esp_h264_enc_del(enc);
        enc = NULL;
      }
      if (true == SystemCamera.GetLiveVideo()) {
        SystemCamera.StopLiveVideo();
      }
      StFps = 0;
      StKbps = 0;
      if (false == wanted) {
        camera_failed = false;
      }
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (false == SystemCamera.GetLiveVideo()) {
      if (false == SystemCamera.StartLiveVideo()) {
        camera_failed = true;
        HangupRequest = true;
        continue;
      }
    }
    if (PEER_CONNECTION_CONNECTED != state) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    if (NULL == enc) {
      /* a new encoder for each connection: it starts with an IDR frame (SPS, PPS) */
      esp_h264_enc_cfg_sw_t cfg = {};
      cfg.pic_type = ESP_H264_RAW_FMT_I420;
      cfg.gop = WEBRTC_VIDEO_GOP;
      cfg.fps = WEBRTC_VIDEO_FPS;
      cfg.res.width = WEBRTC_VIDEO_WIDTH;
      cfg.res.height = WEBRTC_VIDEO_HEIGHT;
      cfg.rc.bitrate = WEBRTC_VIDEO_BITRATE;
      cfg.rc.qp_min = 26;
      cfg.rc.qp_max = 42;
      esp_h264_err_t ret = esp_h264_enc_sw_new(&cfg, &enc);
      if (ESP_H264_ERR_OK == ret) {
        ret = esp_h264_enc_open(enc);
      }
      if (ESP_H264_ERR_OK != ret) {
        SystemLog.AddEvent(LogLevel_Error, F("WebRTC: encoder init failed: "), String((int)ret));
        if (NULL != enc) {
          esp_h264_enc_del(enc);
          enc = NULL;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
      SystemLog.AddEvent(LogLevel_Info, F("WebRTC: encoder started, free internal RAM: "), String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " B");
      next = esp_timer_get_time();
      stat_start = next;
      stat_frames = 0;
      stat_bytes = 0;
    }

    /* frame rate: WEBRTC_VIDEO_FPS, not faster */
    int64_t now = esp_timer_get_time();
    if (now < next) {
      vTaskDelay(pdMS_TO_TICKS(((next - now) / 1000) + 1));
      continue;
    }
    next += frame_us;
    if (next < now) {
      next = now + frame_us;
    }

    if (false == SystemCamera.LiveVideoGetFrameI420(in_frame.raw_data.buffer, WEBRTC_VIDEO_WIDTH, WEBRTC_VIDEO_HEIGHT)) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }

    const int64_t t0 = esp_timer_get_time();
    in_frame.pts = (uint32_t)(t0 / 1000);
    esp_h264_err_t ret = esp_h264_enc_process(enc, &in_frame, &out_frame);
    const int64_t t1 = esp_timer_get_time();
    if (ESP_H264_ERR_OK != ret) {
      SystemLog.AddEvent(LogLevel_Warning, F("WebRTC: encoding failed: "), String((int)ret));
      continue;
    }

    int sent = -1;
    xSemaphoreTake(PcMutex, portMAX_DELAY);
    if (NULL != Pc) {
      sent = peer_connection_send_video(Pc, out_frame.raw_data.buffer, out_frame.length);
    }
    xSemaphoreGive(PcMutex);
    if (sent < 0) {
      StSendErrors++;
    }

    StFrames++;
    StEncodeUs += (t1 - t0);
    stat_frames++;
    stat_bytes += out_frame.length;
    if ((t1 - stat_start) >= 1000000) {
      StFps = stat_frames * 1e6f / (t1 - stat_start);
      StKbps = stat_bytes * 8e3f / (t1 - stat_start);
      stat_frames = 0;
      stat_bytes = 0;
      stat_start = t1;
    }
  }
}

/**
 * @brief Start: buffers, libpeer and the tasks, at the first session
 * @return bool - true = OK
 */
static bool WebRtc_Start() {
  if (true == Started) {
    return true;
  }
  SdpBuf = (char *)heap_caps_calloc(1, WEBRTC_SDP_MAX_LEN, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  PcMutex = xSemaphoreCreateMutex();
  CmdMutex = xSemaphoreCreateMutex();
  CmdDone = xSemaphoreCreateBinary();
  if ((NULL == SdpBuf) || (NULL == PcMutex) || (NULL == CmdMutex) || (NULL == CmdDone) || (0 != peer_init())) {
    SystemLog.AddEvent(LogLevel_Error, F("WebRTC: init failed"));
    return false;
  }
  /* the stack of the peer task is in PSRAM: it saves 16 KB internal RAM, which the WiFi needs for its TX buffers.
     The task does no flash operations */
  if ((pdPASS != xTaskCreatePinnedToCoreWithCaps(WebRtc_TaskPeer, "WebRtcPeer", WEBRTC_PEER_STACK, NULL, 6, NULL, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) ||
      (pdPASS != xTaskCreatePinnedToCore(WebRtc_TaskVideo, "WebRtcVideo", WEBRTC_VIDEO_STACK, NULL, 1, NULL, 1))) {
    SystemLog.AddEvent(LogLevel_Error, F("WebRTC: tasks not created, free internal RAM: "), String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " B");
    return false;
  }
  Started = true;
  SystemLog.AddEvent(LogLevel_Info, F("WebRTC: started, free internal RAM: "), String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " B");
  return true;
}

/**
 * @brief Command for the peer task, wait for the result. Call with CmdMutex taken
 */
static bool WebRtc_Command(WebRtcCmd_enum i_cmd) {
  xSemaphoreTake(CmdDone, 0);
  Cmd = i_cmd;
  if (pdTRUE != xSemaphoreTake(CmdDone, pdMS_TO_TICKS(WEBRTC_CMD_TIMEOUT))) {
    SystemLog.AddEvent(LogLevel_Error, F("WebRTC: command timeout: "), String((int)i_cmd));
    return false;
  }
  return CmdResult;
}

/**
 * @brief New session (request of the viewer): the peer connection and its offer. An existing session ends
 * @param const char *const * - STUN servers "stun:host:port"
 * @param int - count of the STUN servers
 * @param char * - output: SDP of the offer
 * @param size_t - size of the output
 * @return bool - true = offer created
 */
bool WebRtc_Offer(const char *const *i_stun, int i_count, const char *i_turn_url, const char *i_turn_user, const char *i_turn_pass, char *o_sdp, size_t i_size) {
  if (false == WebRtc_Start()) {
    return false;
  }
  /* the camera starts the switch to YUV now (about 1 s), a photo in progress ends its settling */
  LivePrepare = true;
  if (false == SystemCamera.GetLiveVideo()) {
    SystemCamera.SetLiveVideoPending(true);
  }
  xSemaphoreTake(CmdMutex, portMAX_DELAY);
  StunCount = (i_count < WEBRTC_STUN_SERVERS_MAX) ? i_count : WEBRTC_STUN_SERVERS_MAX;
  for (int i = 0; i < StunCount; i++) {
    strlcpy(StunUrls[i], i_stun[i], WEBRTC_STUN_URL_LEN);
  }
  TurnUrl[0] = '\0';
  if (((true == WEBRTC_TURN_ENABLE) || (true == WEBRTC_TURN_FALLBACK)) && (NULL != i_turn_url) && ('\0' != i_turn_url[0]) && (NULL != i_turn_user) && (NULL != i_turn_pass)) {
    strlcpy(TurnUrl, i_turn_url, sizeof(TurnUrl));
    strlcpy(TurnUser, i_turn_user, sizeof(TurnUser));
    strlcpy(TurnPass, i_turn_pass, sizeof(TurnPass));
  }
  bool ret = WebRtc_Command(WebRtcCmd_Offer);
  if ((true == ret) && (strlen(SdpBuf) < i_size)) {
    strlcpy(o_sdp, SdpBuf, i_size);
  } else {
    ret = false;
  }
  xSemaphoreGive(CmdMutex);
  return ret;
}

/**
 * @brief Answer of the viewer (SDP)
 * @param const char * - SDP
 * @return bool - true = set
 */
bool WebRtc_Answer(const char *i_sdp) {
  if ((false == Started) || (strlen(i_sdp) >= WEBRTC_SDP_MAX_LEN)) {
    return false;
  }
  xSemaphoreTake(CmdMutex, portMAX_DELAY);
  strlcpy(SdpBuf, i_sdp, WEBRTC_SDP_MAX_LEN);
  const bool ret = WebRtc_Command(WebRtcCmd_Answer);
  xSemaphoreGive(CmdMutex);
  return ret;
}

/**
 * @brief Trickled ICE candidate of the viewer
 * @param const char * - "a=candidate:..."
 * @return bool - true = added
 */
bool WebRtc_Candidate(const char *i_candidate) {
  if ((false == Started) || (strlen(i_candidate) >= sizeof(CandidateBuf))) {
    return false;
  }
  xSemaphoreTake(CmdMutex, portMAX_DELAY);
  strlcpy(CandidateBuf, i_candidate, sizeof(CandidateBuf));
  const bool ret = WebRtc_Command(WebRtcCmd_Candidate);
  xSemaphoreGive(CmdMutex);
  return ret;
}

/**
 * @brief End the session (stream status STOP from the server)
 */
void WebRtc_Hangup() {
  if (false == Started) {
    return;
  }
  xSemaphoreTake(CmdMutex, portMAX_DELAY);
  WebRtc_Command(WebRtcCmd_Hangup);
  xSemaphoreGive(CmdMutex);
}

/**
 * @brief State of the live video
 * @param WebRtcStatus_t * - output
 */
void WebRtc_GetStatus(WebRtcStatus_t *o_status) {
  const PeerConnectionState state = PcState;
  const bool connected = (PEER_CONNECTION_CONNECTED == state);
  const uint32_t frames = StFrames;
  o_status->State = peer_connection_state_to_string(state);
  o_status->Live = SystemCamera.GetLiveVideo();
  o_status->Sessions = Sessions;
  o_status->ConnectedSec = (true == connected) ? (uint32_t)((esp_timer_get_time() - ConnectedSince) / 1000000) : 0;
  o_status->Fps = StFps;
  o_status->Kbps = StKbps;
  o_status->EncodeMs = (frames > 0) ? (StEncodeUs / 1000.0f / frames) : 0.0f;
  o_status->Frames = frames;
  o_status->SendErrors = StSendErrors;
}

/**
 * @brief New candidate of the camera for the viewer (own relay as a fallback), "candidate:..." for a CANDIDATE message
 * @param char * - output
 * @param size_t - size of the output
 * @return bool - true = a candidate was copied
 */
bool WebRtc_TakeLocalCandidate(char *o_candidate, size_t i_size) {
  if (false == LocalCandidateReady) {
    return false;
  }
  strlcpy(o_candidate, LocalCandidateBuf, i_size);
  LocalCandidateReady = false;
  return true;
}

/* ---------- IPv6 self test ----------
   Does IPv6 work to the internet and back? A STUN binding request over IPv6 to a public STUN server, twice:
   - from the address of the IPv6 host candidate of the offer (bound to it): the answer proves that the router lets the
     answer of a packet of this address in (the same as an ICE check of the camera to the viewer)
   - unbound, like the socket of libpeer: lwIP selects the source address. Another public address than the candidate
     means that the checks of the camera leave with another address than the one the viewer gets in the offer
   Runs once after the first global IPv6 address (and again after a new one, at most every minute). Result in /status */

#define IPV6_TEST_STACK     4096
#define IPV6_TEST_ATTEMPTS  3
#define IPV6_TEST_WAIT_MS   1000

static const char *const Ipv6TestServers[][2] = {{"stun.l.google.com", "19302"}, {"stun.cloudflare.com", "3478"}};
static const char *volatile Ipv6TestResult = "not run";  ///< static string, for /status
static volatile bool Ipv6TestRunning = false;
static volatile int64_t Ipv6TestLastUs = 0;

/**
 * @brief One STUN binding request over IPv6
 * @param const struct sockaddr_in6 * - STUN server
 * @param const struct in6_addr * - source address, NULL = unbound (lwIP selects it)
 * @param struct in6_addr * - output: public address of the answer (XOR-MAPPED-ADDRESS)
 * @param int * - output: errno of sendto, 0 = sent
 * @return int - time of the answer [ms], -1 = no answer
 */
static int WebRtc_Ipv6StunQuery(const struct sockaddr_in6 *i_server, const struct in6_addr *i_src, struct in6_addr *o_mapped, int *o_errno) {
  *o_errno = 0;
  const int fd = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) {
    *o_errno = errno;
    return -1;
  }
  if (NULL != i_src) {
    struct sockaddr_in6 local = {};
    local.sin6_family = AF_INET6;
    local.sin6_addr = *i_src;
    if (0 != bind(fd, (struct sockaddr *)&local, sizeof(local))) {
      *o_errno = errno;
      close(fd);
      return -1;
    }
  }
  struct timeval tv = {0, IPV6_TEST_WAIT_MS * 1000};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  uint8_t req[20] = {0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42};
  esp_fill_random(req + 8, 12);
  int ret = -1;
  for (int attempt = 0; (attempt < IPV6_TEST_ATTEMPTS) && (ret < 0); attempt++) {
    const int64_t start = esp_timer_get_time();
    if (sendto(fd, req, sizeof(req), 0, (const struct sockaddr *)i_server, sizeof(*i_server)) != (int)sizeof(req)) {
      *o_errno = errno;
      vTaskDelay(pdMS_TO_TICKS(IPV6_TEST_WAIT_MS));
      continue;
    }
    *o_errno = 0;
    uint8_t buf[256];
    int len;
    while ((len = recv(fd, buf, sizeof(buf), 0)) >= 20) {
      /* binding success response of this request */
      if ((buf[0] != 0x01) || (buf[1] != 0x01) || (0 != memcmp(buf + 4, req + 4, 16))) {
        continue;
      }
      int total = ((buf[2] << 8) | buf[3]) + 20;
      if (total > len) {
        total = len;
      }
      for (int pos = 20; pos + 4 <= total;) {
        const int at = (buf[pos] << 8) | buf[pos + 1];
        const int al = (buf[pos + 2] << 8) | buf[pos + 3];
        if (pos + 4 + al > total) {
          break;
        }
        if ((0x0020 == at) && (al >= 20) && (0x02 == buf[pos + 5])) {
          uint8_t *a = (uint8_t *)o_mapped;
          for (int i = 0; i < 16; i++) {
            a[i] = buf[pos + 8 + i] ^ req[4 + i]; /* magic cookie + transaction id */
          }
          ret = (int)((esp_timer_get_time() - start) / 1000);
        }
        pos += 4 + ((al + 3) & ~3);
      }
      if (ret >= 0) {
        break;
      }
    }
  }
  close(fd);
  return ret;
}

static void WebRtc_Ipv6TestTask(void *) {
  /* the WiFi start (Socket.IO, NTP, Prusa Connect) first */
  vTaskDelay(pdMS_TO_TICKS(3000));
  Address host = {};
  host.family = AF_INET6;
  if (0 == ports_get_host_addr(&host, NULL)) {
    Ipv6TestResult = "no global address";
    SystemLog.AddEvent(LogLevel_Warning, F("IPv6 self test: no global IPv6 address"));
  } else {
    /* STUN server with an IPv6 address */
    struct sockaddr_in6 server = {};
    const char *server_name = NULL;
    for (size_t i = 0; (i < sizeof(Ipv6TestServers) / sizeof(Ipv6TestServers[0])) && (NULL == server_name); i++) {
      struct addrinfo hints = {};
      hints.ai_family = AF_INET6;
      hints.ai_socktype = SOCK_DGRAM;
      struct addrinfo *res = NULL;
      if ((0 == getaddrinfo(Ipv6TestServers[i][0], Ipv6TestServers[i][1], &hints, &res)) && (NULL != res)) {
        memcpy(&server, res->ai_addr, sizeof(server));
        server_name = Ipv6TestServers[i][0];
      }
      if (NULL != res) {
        freeaddrinfo(res);
      }
    }

    if (NULL == server_name) {
      Ipv6TestResult = "DNS: no IPv6 address of the STUN server";
      SystemLog.AddEvent(LogLevel_Warning, F("IPv6 self test: DNS gives no IPv6 address of the STUN servers"));
    } else {
      struct in6_addr mapped_bound = {}, mapped_any = {};
      int err_bound = 0, err_any = 0;
      const int ms_bound = WebRtc_Ipv6StunQuery(&server, &host.sin6.sin6_addr, &mapped_bound, &err_bound);
      const int ms_any = WebRtc_Ipv6StunQuery(&server, NULL, &mapped_any, &err_any);
      const bool same_bound = (ms_bound >= 0) && (0 == memcmp(&mapped_bound, &host.sin6.sin6_addr, 16));
      const bool same_any = (ms_any >= 0) && (0 == memcmp(&mapped_any, &host.sin6.sin6_addr, 16));

      String msg = String("IPv6 self test (") + server_name + "): candidate address ";
      msg += (ms_bound >= 0) ? ("answered after " + String(ms_bound) + " ms" + (same_bound ? "" : ", public address differs (NAT66?)"))
                             : ((0 != err_bound) ? ("send error " + String(err_bound)) : String("no answer"));
      msg += "; unbound like libpeer ";
      msg += (ms_any >= 0) ? ("answered after " + String(ms_any) + " ms, " + (same_any ? "same address" : "OTHER source address than the candidate"))
                           : ((0 != err_any) ? ("send error " + String(err_any)) : String("no answer"));

      if ((ms_bound >= 0) && (true == same_bound) && (true == same_any)) {
        Ipv6TestResult = "ok";
        SystemLog.AddEvent(LogLevel_Info, msg);
      } else {
        if ((ms_bound < 0) && (ms_any < 0)) {
          Ipv6TestResult = ((0 != err_bound) || (0 != err_any)) ? "send error (no IPv6 route?)" : "no answer (router/firewall?)";
        } else if ((ms_any >= 0) && (false == same_any)) {
          Ipv6TestResult = "other source address than the candidate";
        } else {
          Ipv6TestResult = "partly (see log)";
        }
        SystemLog.AddEvent(LogLevel_Warning, msg);
      }
    }
  }
  Ipv6TestLastUs = esp_timer_get_time();
  Ipv6TestRunning = false;
  vTaskDelete(NULL);
}

/**
 * @brief Start the IPv6 self test (WiFi event of an IPv6 address). Ignored while it runs or within a minute of the last one
 */
void WebRtc_Ipv6SelfTestStart() {
  if ((true == Ipv6TestRunning) || ((0 != Ipv6TestLastUs) && ((esp_timer_get_time() - Ipv6TestLastUs) < 60000000LL))) {
    return;
  }
  Ipv6TestRunning = true;
  Ipv6TestResult = "running";
  if (pdPASS != xTaskCreate(WebRtc_Ipv6TestTask, "Ipv6Test", IPV6_TEST_STACK, NULL, 1, NULL)) {
    Ipv6TestRunning = false;
    Ipv6TestResult = "no memory for the test";
  }
}

const char *WebRtc_Ipv6SelfTestResult() {
  return Ipv6TestResult;
}

#else

bool WebRtc_TakeLocalCandidate(char *, size_t) {
  return false;
}
void WebRtc_Ipv6SelfTestStart() {
}
const char *WebRtc_Ipv6SelfTestResult() {
  return "off";
}

bool WebRtc_Offer(const char *const *, int, const char *, const char *, const char *, char *, size_t) {
  return false;
}
bool WebRtc_Answer(const char *) {
  return false;
}
bool WebRtc_Candidate(const char *) {
  return false;
}
void WebRtc_Hangup() {
}
void WebRtc_GetStatus(WebRtcStatus_t *o_status) {
  *o_status = {};
  o_status->State = "off";
}

#endif

/* EOF */
