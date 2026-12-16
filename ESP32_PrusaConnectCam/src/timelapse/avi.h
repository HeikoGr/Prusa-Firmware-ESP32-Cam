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
  SemaphoreHandle_t mutex;       ///< guards start/stop vs. frame append

  void WriteHeader();            ///< write the 224-byte AVI header (placeholders)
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
  uint32_t GetPlayableFrames();  ///< frames ReadFrame() can return, 0 = nothing to show
  bool ReadFrame(uint32_t i_frame, uint8_t **o_buf, size_t *o_len, uint32_t i_timeout);  ///< one JPEG frame of the running or last recording
};

extern AviRecorder TimelapseAvi;  ///< global timelapse AVI recorder

#endif // ENABLE_TIMELAPSE_VIDEO
/* EOF */
