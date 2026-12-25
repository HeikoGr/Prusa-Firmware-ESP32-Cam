/**
   @file prusalink.h

   @brief Poll the printer's local PrusaLink API (v1) for print state.

   On a Prusa Core One (Buddy firmware) this reads GET /api/v1/status with an
   X-Api-Key header and interprets printer.state. When a print becomes active
   it can auto-start the MJPEG-AVI timelapse recording, and stop/finalize it
   when the print finishes.

   @bug: no known bug
*/

#pragma once

#include <Arduino.h>
#include <memory>
#include "../../mcu_cfg.h"

#if (defined(ENABLE_PRUSALINK) && (true == ENABLE_PRUSALINK))

/* Values of the printer from the last successful poll. Negative times: the printer does not know them */
struct PrusaLinkInfo_t {
  bool Valid;              ///< the last poll was successful
  bool HasJob;             ///< a print is loaded (running, paused, finished and not confirmed)
  int32_t JobId;           ///< id of the print
  float Progress;          ///< [%]
  int32_t TimeRemaining;   ///< [s]
  int32_t TimePrinting;    ///< [s]
  int32_t FilamentChangeIn;  ///< time to the next filament change or pause [s]
  float TempNozzle, TargetNozzle;  ///< [*C]
  float TempBed, TargetBed;  ///< [*C]
  float AxisZ;             ///< [mm]
  int32_t Speed, Flow;     ///< [%]
  int32_t FanPrint, FanHotend;  ///< [rpm]
  String FileName;         ///< name of the printed file, empty = not known yet
  size_t ThumbLen;         ///< size of the preview image, 0 = no image
};
PrusaLinkInfo_t PrusaLink_GetInfo();

/* Preview image (PNG) of the current print, NULL = no image. The caller shares the memory, a new print does not release it */
std::shared_ptr<uint8_t> PrusaLink_GetThumbnail(size_t *o_len);
String PrusaLink_GetThumbStatus();  ///< result of the last download, why there is no image

/* Poll the PrusaLink API. Rate-limited internally to PRUSALINK_POLL_INTERVAL_S;
   safe to call frequently from a periodic task. */
void PrusaLink_Poll();

/* Last known printer state string (e.g. "PRINTING", "IDLE", "offline"). */
String PrusaLink_GetState();

/* True while the printer is actively printing (PRINTING or PAUSED). */
bool PrusaLink_IsPrinting();

/* Runtime enable/disable of auto start/stop of the timelapse on print. */
void PrusaLink_SetAutoTimelapse(bool);
bool PrusaLink_GetAutoTimelapse();

/* Printer IP + API key config (stored in EEPROM). */
void PrusaLink_LoadCfg();
void PrusaLink_SetConfig(String i_ip, String i_key);  ///< blank key = keep current
String PrusaLink_GetIp();
bool PrusaLink_IsKeySet();

#endif // ENABLE_PRUSALINK
/* EOF */
