/**
   @file prusalink.cpp

   @brief PrusaLink (v1) print-state poller. See prusalink.h.

   @bug: no known bug
*/

#include "prusalink.h"
#include "print_start.h"

#if (defined(ENABLE_PRUSALINK) && (true == ENABLE_PRUSALINK))

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <esp_task_wdt.h>
#include <lwip/priv/tcp_priv.h>
#include <lwip/tcpip.h>

#include "../logging/log.h"
#include "../camera/camera.h"
#include "../timelapse/avi.h"
#include "../system/cfg.h"
#include "../system/system.h"

static String currentState = F("unknown");
static bool wasPrinting = false;
static PrintStart printStart;      ///< only in the poll task
static bool autoStartedRecording = false;
static uint32_t lastPollMs = 0;
static bool autoTimelapseEnabled = PRUSALINK_AUTO_TIMELAPSE;  ///< runtime toggle (default from mcu_cfg.h)
static String plIp = "";           ///< printer IP (from config)
static String plKey = "";          ///< API key (from config)
static bool plCfgLoaded = false;   ///< config loaded from EEPROM

static SemaphoreHandle_t infoMutex = xSemaphoreCreateMutex();  ///< guards info and thumb, the web server reads them
static PrusaLinkInfo_t info = {};
static std::shared_ptr<uint8_t> thumb;  ///< preview image of the print, info.ThumbLen
static int32_t loadedJobId = -1;   ///< print with the loaded file name and preview image, only in the poll task
static String thumbStatus = F("no print since the start of the camera");  ///< result of the last download of the preview image, infoMutex
static uint8_t jobAttempts = 0;    ///< failed attempts for this print

/**
   @brief Send the TCP acknowledgement now. The printer sends one packet of 1 KB and waits for its acknowledgement. lwIP delays it
          by up to 250 ms, and the download then stalls after 3 to 5 packets (measured with a Core One: the printer repeats the
          packet once and does not continue). With an immediate acknowledgement the image needs less than 1 s.
   @param uint16_t - local port of the connection
*/
static void PrusaLink_AckNow(uint16_t i_local_port) {
  LOCK_TCPIP_CORE();
  for (struct tcp_pcb *pcb = tcp_active_pcbs; NULL != pcb; pcb = pcb->next) {
    if (pcb->local_port == i_local_port) {
      tcp_ack_now(pcb);
      tcp_output(pcb);
      break;
    }
  }
  UNLOCK_TCPIP_CORE();
}

/* target of HTTPClient::writeToStream(): PSRAM buffer with a limit of size and time */
class ThumbSink : public Stream {
public:
  uint8_t *Buf = (uint8_t *)heap_caps_malloc(PRUSALINK_THUMB_MAX_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  size_t Len = 0;
  uint32_t Start = millis();
  uint16_t LocalPort;

  explicit ThumbSink(uint16_t i_local_port) : LocalPort(i_local_port) {}

  ~ThumbSink() { heap_caps_free(Buf); }
  size_t write(uint8_t i_data) override { return write(&i_data, 1); }
  size_t write(const uint8_t *i_data, size_t i_len) override {
    esp_task_wdt_reset();
    if ((NULL == Buf) || (i_len > (PRUSALINK_THUMB_MAX_SIZE - Len)) || ((millis() - Start) > PRUSALINK_THUMB_TIMEOUT_MS)) {
      return 0;  /* HTTPClient ends the download with an error */
    }
    memcpy(Buf + Len, i_data, i_len);
    Len += i_len;
    PrusaLink_AckNow(LocalPort);
    return i_len;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};

/* load the printer IP + API key from EEPROM */
void PrusaLink_LoadCfg() {
  plIp = SystemConfig.LoadPrusaLinkIp();
  plKey = SystemConfig.LoadPrusaLinkApiKey();
  plCfgLoaded = true;
}

/* update the printer IP + API key and persist them (blank key = keep current) */
void PrusaLink_SetConfig(String i_ip, String i_key) {
  if (i_ip.length() > 0) {
    plIp = i_ip;
    SystemConfig.SavePrusaLinkIp(i_ip);
  }
  if (i_key.length() > 0) {
    plKey = i_key;
    SystemConfig.SavePrusaLinkApiKey(i_key);
  }
  plCfgLoaded = true;
  lastPollMs = 0;  /* poll again promptly with the new config */
}

String PrusaLink_GetIp() {
  if (false == plCfgLoaded) { PrusaLink_LoadCfg(); }
  return plIp;
}

bool PrusaLink_IsKeySet() {
  if (false == plCfgLoaded) { PrusaLink_LoadCfg(); }
  return (plKey.length() > 0);
}

/* Consider these states as "a print is active" (recording should run) */
static bool StateIsActive(const String &s) {
  return (s == F("PRINTING")) || (s == F("PAUSED"));
}

#if (defined(ENABLE_TIMELAPSE_VIDEO) && (true == ENABLE_TIMELAPSE_VIDEO))
/**
   @brief Start a timelapse video for the current print (auto).
*/
static void PrusaLink_StartTimelapse() {
  if (false == SystemLog.GetCardDetectedStatus()) {
    SystemLog.AddEvent(LogLevel_Warning, F("[PrusaLink] Print started but no SD card - timelapse skipped"));
    return;
  }
  if (true == TimelapseAvi.IsRecording()) {
    return;  /* already recording (e.g. started manually) */
  }
  if (false == SystemLog.CheckDir(SD_MMC, TIMELAPS_PHOTO_FOLDER)) {
    SystemLog.CreateDir(SD_MMC, TIMELAPS_PHOTO_FOLDER);
  }
  String fn = String(TIMELAPS_PHOTO_FOLDER) + "/" + TIMELAPS_VIDEO_PREFIX + SystemLog.GetSystemTime() + TIMELAPS_VIDEO_SUFFIX;
  if (true == TimelapseAvi.Begin(fn, SystemCamera.GetFrameSizeWidth(), SystemCamera.GetFrameSizeHeight(), TIMELAPS_VIDEO_FPS)) {
    autoStartedRecording = true;
    SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Print started - timelapse recording: "), fn);
  }
}

/**
   @brief Stop the auto-started timelapse video when the print ends.
*/
static void PrusaLink_StopTimelapse() {
  if ((true == TimelapseAvi.IsRecording()) && (true == autoStartedRecording)) {
    TimelapseAvi.End();
    SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Print ended - timelapse stopped"));
  }
  autoStartedRecording = false;
}
#endif

/**
   @brief Handle a printer-state transition.
*/
static void PrusaLink_HandleState(const String &state) {
  bool printing = StateIsActive(state);

  if ((true == printing) && (false == wasPrinting)) {
    SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Printer state -> "), state);
#if (false == PRUSALINK_TIMELAPSE_WAIT) && (defined(ENABLE_TIMELAPSE_VIDEO) && (true == ENABLE_TIMELAPSE_VIDEO))
    if (true == autoTimelapseEnabled) {
      PrusaLink_StartTimelapse();
    }
#endif
  } else if ((false == printing) && (true == wasPrinting)) {
    SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Printer state -> "), state);
#if (defined(ENABLE_TIMELAPSE_VIDEO) && (true == ENABLE_TIMELAPSE_VIDEO))
    PrusaLink_StopTimelapse();  /* always finalize an auto-started recording, even if just disabled */
#endif
  }

  wasPrinting = printing;
}

/**
   @brief Focus the camera and start the timelapse, when the printing really starts.
*/
static void PrusaLink_HandlePrintStart(const String &state, int32_t i_job_id, float i_temp, float i_target) {
  const PrintStart::Actions act = printStart.Update(StateIsActive(state), (state == F("PRINTING")), i_job_id, i_temp, i_target, millis());
#if (true == ENABLE_AUTOFOCUS_ON_PRINT)
  if (true == act.Focus) {
    SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Printing is running - focus the camera"));
    SystemCamera.AutofocusSingle();
  }
#endif
#if (true == PRUSALINK_TIMELAPSE_WAIT) && (defined(ENABLE_TIMELAPSE_VIDEO) && (true == ENABLE_TIMELAPSE_VIDEO))
  if ((true == act.Record) && (true == autoTimelapseEnabled)) {
    PrusaLink_StartTimelapse();
  }
#endif
}

/**
   @brief GET request to the printer.
   @return http code, the caller ends the request with http.end()
*/
static int PrusaLink_Get(HTTPClient &http, WiFiClient &client, const String &i_path) {
  esp_task_wdt_reset();
  http.setReuse(false);
  http.setConnectTimeout(PRUSALINK_HTTP_TIMEOUT_MS);
  http.setTimeout(PRUSALINK_HTTP_TIMEOUT_MS);
  if (false == http.begin(client, "http://" + plIp + i_path)) {
    return HTTPC_ERROR_CONNECTION_REFUSED;
  }
  http.addHeader("X-Api-Key", plKey);
  int code = http.GET();
  esp_task_wdt_reset();
  return code;
}

/**
   @brief Remember the result of the download of the preview image, for the log and /pl_thumb.
*/
static void PrusaLink_SetThumbStatus(const String &i_status) {
  SystemLog.AddEvent(LogLevel_Warning, F("[PrusaLink] Preview image: "), i_status);
  xSemaphoreTake(infoMutex, portMAX_DELAY);
  thumbStatus = i_status;
  xSemaphoreGive(infoMutex);
}

String PrusaLink_GetThumbStatus() {
  xSemaphoreTake(infoMutex, portMAX_DELAY);
  String ret = thumbStatus;
  xSemaphoreGive(infoMutex);
  return ret;
}

/**
   @brief Percent-encode the path of a file, the printer decodes it.
*/
static String PrusaLink_EncodePath(const String &i_path) {
  String ret;
  for (size_t i = 0; i < i_path.length(); i++) {
    const uint8_t c = (uint8_t)i_path[i];
    if (((c < 0x80) && isalnum(c)) || (('\0' != c) && (NULL != strchr("/._~-", c)))) {
      ret += (char)c;
    } else {
      char hex[4];
      snprintf(hex, sizeof(hex), "%%%02X", c);
      ret += hex;
    }
  }
  return ret;
}

/**
   @brief Load the preview image of the print.
   @param const String & - path from the job, e.g. /thumb/l/usb/FILE~1.BGC
   @return true = loaded. false = try it again
*/
static bool PrusaLink_LoadThumbnail(String i_path) {
  if (false == i_path.startsWith("/")) {
    PrusaLink_SetThumbStatus(F("the printer reports no path"));
    return false;
  }
  i_path = PrusaLink_EncodePath(i_path);

  WiFiClient client;
  HTTPClient http;
  const uint32_t start = millis();
  int code = PrusaLink_Get(http, client, i_path);
  if (200 != code) {
    String answer = (code > 0) ? http.getString().substring(0, 120) : HTTPClient::errorToString(code);
    http.end();
    PrusaLink_SetThumbStatus("HTTP " + String(code) + " for " + i_path + ": " + answer);
    return false;
  }

  ThumbSink sink(client.localPort());
  int ret = http.writeToStream(&sink);
  http.end();
  client.stop();
  const String how = String(millis() - start) + " ms, attempt " + String(jobAttempts);
  static const uint8_t png[4] = { 0x89, 'P', 'N', 'G' };
  if ((ret < 0) || (sink.Len < sizeof(png)) || (0 != memcmp(sink.Buf, png, sizeof(png)))) {
    PrusaLink_SetThumbStatus("download failed for " + i_path + ", result " + String(ret) + ", " + String(sink.Len) + " B, " + how);
    return false;
  }

  /* keep only the used part of the buffer */
  uint8_t *data = (uint8_t *)heap_caps_malloc(sink.Len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (NULL == data) {
    PrusaLink_SetThumbStatus(F("no memory"));
    return false;
  }
  memcpy(data, sink.Buf, sink.Len);
  xSemaphoreTake(infoMutex, portMAX_DELAY);
  thumb = std::shared_ptr<uint8_t>(data, heap_caps_free);
  info.ThumbLen = sink.Len;
  thumbStatus = "loaded, " + String(sink.Len) + " B, " + how;
  xSemaphoreGive(infoMutex);
  SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Preview image: "), PrusaLink_GetThumbStatus());
  return true;
}

/**
   @brief Load the file name and the preview image once for each print.
*/
static void PrusaLink_LoadJob(int32_t i_job_id) {
  if ((i_job_id == loadedJobId) || (jobAttempts >= PRUSALINK_JOB_ATTEMPTS)) {
    return;
  }
  jobAttempts++;

  String thumbPath;
  {
    WiFiClient client;
    HTTPClient http;
    int code = PrusaLink_Get(http, client, "/api/v1/job");
    String payload = (200 == code) ? http.getString() : String("");
    http.end();

    JsonDocument doc(&SystemJsonAllocator);
    if ((200 != code) || deserializeJson(doc, payload) || ((doc["id"] | -1) != i_job_id)) {
      PrusaLink_SetThumbStatus("no answer for the print " + String(i_job_id) + ", HTTP " + String(code) + ", " + String(payload.length()) + " B");
      return;
    }
    const char *name = doc["file"]["display_name"] | (doc["file"]["name"] | "");
    thumbPath = doc["file"]["refs"]["thumbnail"] | "";
    xSemaphoreTake(infoMutex, portMAX_DELAY);
    info.FileName = name;
    xSemaphoreGive(infoMutex);
  }

  if (true == PrusaLink_LoadThumbnail(thumbPath)) {
    loadedJobId = i_job_id;
  }
}

/**
   @brief Take over the values of the printer from /api/v1/status.
*/
static void PrusaLink_UpdateInfo(JsonDocument &doc) {
  JsonObject job = doc["job"];
  JsonObject printer = doc["printer"];

  xSemaphoreTake(infoMutex, portMAX_DELAY);
  const int32_t jobId = job["id"] | -1;
  const bool newJob = (jobId != info.JobId) || (false == info.HasJob);
  if (true == newJob) {
    info.FileName = "";
    info.ThumbLen = 0;
    thumb.reset();
  }
  info.HasJob = (jobId >= 0);
  info.JobId = jobId;
  info.Progress = job["progress"] | 0.0f;
  info.TimeRemaining = job["time_remaining"] | -1;
  info.TimePrinting = job["time_printing"] | -1;
  info.FilamentChangeIn = job["filament_change_in"] | -1;
  info.TempNozzle = printer["temp_nozzle"] | 0.0f;
  info.TargetNozzle = printer["target_nozzle"] | 0.0f;
  info.TempBed = printer["temp_bed"] | 0.0f;
  info.TargetBed = printer["target_bed"] | 0.0f;
  info.AxisZ = printer["axis_z"] | 0.0f;
  info.Speed = printer["speed"] | 0;
  info.Flow = printer["flow"] | 0;
  info.FanPrint = printer["fan_print"] | 0;
  info.FanHotend = printer["fan_hotend"] | 0;
  info.Valid = true;
  xSemaphoreGive(infoMutex);

  if (true == newJob) {
    loadedJobId = -1;
    jobAttempts = 0;
  }
}

/* the last poll failed, the values are old */
static void PrusaLink_InvalidateInfo() {
  xSemaphoreTake(infoMutex, portMAX_DELAY);
  info.Valid = false;
  xSemaphoreGive(infoMutex);
}

PrusaLinkInfo_t PrusaLink_GetInfo() {
  xSemaphoreTake(infoMutex, portMAX_DELAY);
  PrusaLinkInfo_t ret = info;
  xSemaphoreGive(infoMutex);
  return ret;
}

std::shared_ptr<uint8_t> PrusaLink_GetThumbnail(size_t *o_len) {
  xSemaphoreTake(infoMutex, portMAX_DELAY);
  std::shared_ptr<uint8_t> ret = thumb;
  *o_len = info.ThumbLen;
  xSemaphoreGive(infoMutex);
  return ret;
}

/**
   @brief Poll the PrusaLink API for the current printer state.
*/
void PrusaLink_Poll() {
  /* rate limit */
  if ((lastPollMs != 0) && ((millis() - lastPollMs) < (PRUSALINK_POLL_INTERVAL_S * 1000UL))) {
    return;
  }
  lastPollMs = millis();

  if (false == plCfgLoaded) {
    PrusaLink_LoadCfg();
  }

  if (WL_CONNECTED != WiFi.status()) {
    currentState = F("no wifi");
    PrusaLink_InvalidateInfo();
    return;
  }
  if (plKey.length() == 0) {
    currentState = F("no api key");
    PrusaLink_InvalidateInfo();
    return;
  }

  bool ok = false;
  int32_t jobId = -1;
  WiFiClient client;
  HTTPClient http;
  int code = PrusaLink_Get(http, client, "/api/v1/status");
  if (code == 200) {
    String payload = http.getString();
    JsonDocument doc(&SystemJsonAllocator);
    DeserializationError err = deserializeJson(doc, payload);
    if (err) {
      currentState = F("bad json");
    } else {
      const char *st = doc["printer"]["state"] | "UNKNOWN";
      currentState = String(st);
      PrusaLink_UpdateInfo(doc);
      jobId = doc["job"]["id"] | -1;
      ok = true;
      PrusaLink_HandleState(currentState);
      PrusaLink_HandlePrintStart(currentState, jobId, doc["printer"]["temp_nozzle"] | 0.0f, doc["printer"]["target_nozzle"] | 0.0f);
    }
  } else if (code == 401 || code == 403) {
    currentState = F("auth failed");
  } else {
    currentState = "offline (" + String(code) + ")";
  }

  http.end();

  if (false == ok) {
    PrusaLink_InvalidateInfo();
  } else if (jobId >= 0) {
    PrusaLink_LoadJob(jobId);
  }
}

String PrusaLink_GetState() {
  return currentState;
}

bool PrusaLink_IsPrinting() {
  return StateIsActive(currentState);
}

void PrusaLink_SetAutoTimelapse(bool i_data) {
  autoTimelapseEnabled = i_data;
  SystemLog.AddEvent(LogLevel_Info, F("[PrusaLink] Auto timelapse: "), String(i_data ? "enabled" : "disabled"));
}

bool PrusaLink_GetAutoTimelapse() {
  return autoTimelapseEnabled;
}

#endif // ENABLE_PRUSALINK
/* EOF */
