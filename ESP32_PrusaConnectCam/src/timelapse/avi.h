/**
   @file avi.h

   @brief Minimal MJPEG-AVI writer for on-device timelapse video.

   Wraps the camera's JPEG frames into a standard AVI (MJPG) container on the
   SD card, timestamp-named. The header is patched after every frame, so the
   file stays playable even if recording is interrupted (e.g. power loss).
   The size of every frame is kept in PSRAM and a standard idx1 index is
   written when the recording ends, so players can seek straight away (VLC no
   longer asks to build an index). A file cut short by a power loss has no
   idx1 but still plays, as before.

   @bug: no known bug
*/

#pragma once

#include <Arduino.h>
#include <FS.h>
#include <SD_MMC.h>

#include "../../mcu_cfg.h"

#if (defined(ENABLE_TIMELAPSE_VIDEO) && (true == ENABLE_TIMELAPSE_VIDEO))

/* why the last recording could not start or was stopped */
enum AviError_enum {
  AviError_None = 0,             ///< no error
  AviError_Create,               ///< file can not be created
  AviError_Write,                ///< data were not written to the card
};

class AviRecorder {
private:
  File file;                     ///< open AVI file
  bool recording;                ///< true while a recording is active
  uint32_t frameCount;           ///< frames written
  uint32_t moviBytes;            ///< bytes of frame data in the movi list (chunks incl. headers/pad)
  uint16_t width;                ///< frame width
  uint16_t height;               ///< frame height
  uint16_t fps;                  ///< playback frames per second
  uint32_t *frameSizes;          ///< JPEG size of each frame (PSRAM), for idx1 and ReadFrame(). Kept after the end of the recording
  uint32_t frameSizesCap;        ///< entries allocated in frameSizes
  bool indexOk;                  ///< false if frameSizes could not grow (no idx1 then)
  uint32_t maxFrameLen;          ///< largest frame, for dwSuggestedBufferSize
  String path;                   ///< current file path
  volatile AviError_enum lastError;  ///< error of the last recording, cleared with the next successful start
  volatile int lastErrno;        ///< errno of the error, 0 = unknown
  SemaphoreHandle_t mutex;       ///< guards start/stop vs. frame append

  bool WriteHeader();            ///< write the 224-byte AVI header (placeholders)
  void SetError(AviError_enum, int);  ///< remember the error and write it to the log
  void PatchHeader();            ///< patch size/count fields to the current state
  bool RememberFrame(uint32_t);  ///< store one frame size for the index
  bool WriteIndex();             ///< append idx1 and patch the header to include it
  void FreeIndex();              ///< release the frame-size table

public:
  AviRecorder();
  ~AviRecorder(){};

  bool Begin(String i_path, uint16_t i_w, uint16_t i_h, uint16_t i_fps);
  bool AddFrame(const uint8_t *i_jpeg, size_t i_len);
  bool End();
  bool IsRecording();
  uint32_t GetFrameCount();
  String GetPath();
  bool DeleteOldest(String *o_name, uint32_t *o_size);  ///< delete the oldest video, never the newest one or the current recording
  String GetErrorText();         ///< error of the last recording for the user, empty = no error
  uint32_t GetPlayableFrames();  ///< frames ReadFrame() can return, 0 = nothing to show
  bool ReadFrame(uint32_t i_frame, uint8_t **o_buf, size_t *o_len, uint32_t i_timeout);  ///< one JPEG frame of the running or last recording
};

extern AviRecorder TimelapseAvi;  ///< global timelapse AVI recorder

void Timelapse_CleanCard();            ///< delete the oldest videos when the card is almost full
void Timelapse_SetClean(bool);         ///< automatic deletion on/off, saved in the configuration
bool Timelapse_GetClean();

#endif // ENABLE_TIMELAPSE_VIDEO
/* EOF */
