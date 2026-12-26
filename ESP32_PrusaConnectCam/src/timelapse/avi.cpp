/**
   @file avi.cpp

   @brief Minimal MJPEG-AVI writer for on-device timelapse video. See avi.h.

   @bug: no known bug
*/

#include "avi.h"

#if (defined(ENABLE_TIMELAPSE_VIDEO) && (true == ENABLE_TIMELAPSE_VIDEO))

#include "../logging/log.h"
#include <esp_heap_caps.h>
#include <errno.h>
#include <esp_task_wdt.h>
#include "../system/cfg.h"

AviRecorder TimelapseAvi;

#define AVI_HEADER_SIZE   224   ///< bytes before the first frame chunk

/* header field offsets that get patched */
#define OFF_RIFF_SIZE     4     ///< RIFF chunk size (fileSize - 8)
#define OFF_TOTAL_FRAMES  48    ///< avih dwTotalFrames
#define OFF_STRH_LENGTH   140   ///< strh dwLength (frame count)
#define OFF_MOVI_SIZE     216   ///< movi LIST size (4 + moviBytes)
#define OFF_AVIH_FLAGS    44    ///< avih dwFlags (AVIF_HASINDEX once idx1 is written)
#define OFF_AVIH_SUGBUF   60    ///< avih dwSuggestedBufferSize
#define OFF_STRH_SUGBUF   144   ///< strh dwSuggestedBufferSize

#define AVIF_HASINDEX     0x00000010  ///< avih flag: file has an idx1 chunk
#define AVIIF_KEYFRAME    0x00000010  ///< idx1 flag: every MJPEG frame is a key frame
#define IDX_GROW_FRAMES   1024        ///< frame-size table grows by this many entries (4 KB)
#define IDX_WRITE_BATCH   32          ///< idx1 entries written per SD write (512 bytes)

/* little-endian helpers into a byte buffer */
static void put_u32(uint8_t *b, uint32_t v) {
  b[0] = v & 0xFF; b[1] = (v >> 8) & 0xFF; b[2] = (v >> 16) & 0xFF; b[3] = (v >> 24) & 0xFF;
}
static void put_u16(uint8_t *b, uint16_t v) {
  b[0] = v & 0xFF; b[1] = (v >> 8) & 0xFF;
}
static void put_4cc(uint8_t *b, const char *cc) {
  b[0] = cc[0]; b[1] = cc[1]; b[2] = cc[2]; b[3] = cc[3];
}

AviRecorder::AviRecorder() {
  recording = false;
  frameCount = 0;
  moviBytes = 0;
  width = 0;
  height = 0;
  fps = 10;
  frameSizes = NULL;
  frameSizesCap = 0;
  indexOk = false;
  maxFrameLen = 0;
  lastError = AviError_None;
  lastErrno = 0;
  mutex = xSemaphoreCreateMutex();
}

/**
   @brief Store one frame's JPEG size for the idx1 index. The table lives in
          PSRAM and grows 4 KB at a time (about 1024 frames); at 4 bytes a frame
          even a 24 h print at one frame every 10 s needs only ~35 KB.
   @return false if the table could not grow (the recording then simply ends
           without idx1, as before).
*/
bool AviRecorder::RememberFrame(uint32_t i_len) {
  if (false == indexOk) {
    return false;
  }
  if (frameCount >= frameSizesCap) {
    uint32_t newCap = frameSizesCap + IDX_GROW_FRAMES;
    uint32_t *p = (uint32_t *)heap_caps_realloc(frameSizes, newCap * sizeof(uint32_t), MALLOC_CAP_SPIRAM);
    if (p == NULL) {
      p = (uint32_t *)realloc(frameSizes, newCap * sizeof(uint32_t));  /* no PSRAM: internal RAM */
    }
    if (p == NULL) {
      SystemLog.AddEvent(LogLevel_Warning, F("[AVI] No memory for the frame index - the file will have no idx1 (still plays, seeking may be slow)"));
      FreeIndex();
      return false;
    }
    frameSizes = p;
    frameSizesCap = newCap;
  }
  frameSizes[frameCount] = i_len;
  return true;
}

/**
   @brief Release the frame-size table.
*/
void AviRecorder::FreeIndex() {
  if (frameSizes != NULL) {
    free(frameSizes);
  }
  frameSizes = NULL;
  frameSizesCap = 0;
  indexOk = false;
}

/**
   @brief Append a standard idx1 chunk after the movi list, then patch the
          header so the RIFF size and avih flags include it.

          Each entry is { '00dc', AVIIF_KEYFRAME, offset, size }, with the offset
          counted from the 'movi' four-character code (first frame = 4), as
          ffmpeg and VirtualDub write it. The index is written and flushed
          BEFORE the RIFF size is grown, so a power loss in the middle leaves
          the same playable (index-less) file as before.
   @return true if idx1 was written
*/
bool AviRecorder::WriteIndex() {
  if ((false == indexOk) || (frameSizes == NULL) || (frameCount == 0)) {
    return false;
  }

  const uint32_t idxBytes = 16UL * frameCount;
  uint8_t buf[16 * IDX_WRITE_BATCH];

  file.seek(AVI_HEADER_SIZE + moviBytes);
  put_4cc(buf, "idx1");
  put_u32(buf + 4, idxBytes);
  if (file.write(buf, 8) != 8) {
    return false;
  }

  uint32_t offset = 4;  /* relative to the 'movi' fourcc */
  uint32_t n = 0;
  for (uint32_t i = 0; i < frameCount; i++) {
    uint8_t *e = buf + 16 * n;
    put_4cc(e, "00dc");
    put_u32(e + 4, AVIIF_KEYFRAME);
    put_u32(e + 8, offset);
    put_u32(e + 12, frameSizes[i]);
    offset += 8 + frameSizes[i] + (frameSizes[i] & 1);
    n++;
    if ((n == IDX_WRITE_BATCH) || (i == frameCount - 1)) {
      if (file.write(buf, 16 * n) != 16 * n) {
        return false;
      }
      n = 0;
    }
  }
  file.flush();

  /* now point the header at the index */
  uint8_t b[4];
  put_u32(b, AVI_HEADER_SIZE + moviBytes + 8 + idxBytes - 8);  file.seek(OFF_RIFF_SIZE);   file.write(b, 4);
  put_u32(b, AVIF_HASINDEX);                                    file.seek(OFF_AVIH_FLAGS);  file.write(b, 4);
  put_u32(b, maxFrameLen + 8);                                  file.seek(OFF_AVIH_SUGBUF); file.write(b, 4);
  put_u32(b, maxFrameLen + 8);                                  file.seek(OFF_STRH_SUGBUF); file.write(b, 4);
  file.flush();
  return true;
}

/**
   @brief Remember why the recording failed and write it to the log.
   @param i_error - error
   @param i_errno - errno of the failed operation, 0 = unknown
*/
void AviRecorder::SetError(AviError_enum i_error, int i_errno) {
  lastErrno = i_errno;
  lastError = i_error;
  SystemLog.AddEvent(LogLevel_Error, "[AVI] " + GetErrorText() + " File: " + path + ", frames: " + String(frameCount) + ", errno: " + String(i_errno));
}

/**
   @brief Error of the last recording as a text for the user (web page, log).
   @return empty string if there is no error
*/
String AviRecorder::GetErrorText() {
  const AviError_enum error = lastError;
  if (AviError_None == error) {
    return "";
  }
  if (ENOSPC == lastErrno) {
    return F("Recording failed: the SD card has no free space.");
  }
  if (AviError_Create == error) {
    return F("Recording failed: cannot create the video file on the SD card. Check, format or replace the card.");
  }
  return F("Recording failed: cannot write to the SD card. Check, format or replace the card.");
}

/**
   @brief Build and write the 224-byte MJPEG-AVI header (counts/sizes = 0).
   @return true if the header is on the card
*/
bool AviRecorder::WriteHeader() {
  uint8_t h[AVI_HEADER_SIZE];
  memset(h, 0, sizeof(h));

  uint32_t usPerFrame = (fps > 0) ? (1000000UL / fps) : 100000UL;

  put_4cc(h + 0, "RIFF");
  put_u32(h + 4, AVI_HEADER_SIZE - 8);   /* patched */
  put_4cc(h + 8, "AVI ");

  put_4cc(h + 12, "LIST");
  put_u32(h + 16, 192);                  /* hdrl LIST size (fixed) */
  put_4cc(h + 20, "hdrl");

  put_4cc(h + 24, "avih");
  put_u32(h + 28, 56);
  put_u32(h + 32, usPerFrame);           /* dwMicroSecPerFrame */
  put_u32(h + 48, 0);                    /* dwTotalFrames (patched) */
  put_u32(h + 56, 1);                    /* dwStreams */
  put_u32(h + 64, width);                /* dwWidth */
  put_u32(h + 68, height);               /* dwHeight */

  put_4cc(h + 88, "LIST");
  put_u32(h + 92, 116);                  /* strl LIST size (fixed) */
  put_4cc(h + 96, "strl");

  put_4cc(h + 100, "strh");
  put_u32(h + 104, 56);
  put_4cc(h + 108, "vids");
  put_4cc(h + 112, "MJPG");
  put_u32(h + 128, 1);                   /* dwScale */
  put_u32(h + 132, fps);                 /* dwRate -> fps = rate/scale */
  put_u32(h + 140, 0);                   /* dwLength (patched) */
  put_u16(h + 160, width);               /* rcFrame.right */
  put_u16(h + 162, height);              /* rcFrame.bottom */

  put_4cc(h + 164, "strf");
  put_u32(h + 168, 40);
  put_u32(h + 172, 40);                  /* biSize */
  put_u32(h + 176, width);               /* biWidth */
  put_u32(h + 180, height);              /* biHeight */
  put_u16(h + 184, 1);                   /* biPlanes */
  put_u16(h + 186, 24);                  /* biBitCount */
  put_4cc(h + 188, "MJPG");              /* biCompression */

  put_4cc(h + 212, "LIST");
  put_u32(h + 216, 4);                   /* movi LIST size (patched) */
  put_4cc(h + 220, "movi");

  /* write() only fills the buffer and flush() returns no status: the size of the file on the card shows the result */
  errno = 0;
  file.seek(0);
  size_t written = file.write(h, sizeof(h));
  file.flush();
  int err = errno;
  bool ok = (written == sizeof(h)) && (file.size() >= sizeof(h));
  errno = err;  /* for the caller, size() can change it */
  return ok;
}

/**
   @brief Patch the size/count fields to reflect the current frame count.
*/
void AviRecorder::PatchHeader() {
  uint8_t b[4];
  put_u32(b, AVI_HEADER_SIZE + moviBytes - 8);  file.seek(OFF_RIFF_SIZE);    file.write(b, 4);
  put_u32(b, frameCount);                        file.seek(OFF_TOTAL_FRAMES); file.write(b, 4);
  put_u32(b, frameCount);                        file.seek(OFF_STRH_LENGTH);  file.write(b, 4);
  put_u32(b, 4 + moviBytes);                     file.seek(OFF_MOVI_SIZE);    file.write(b, 4);
  file.flush();
}

/**
   @brief Start a new AVI recording.
*/
bool AviRecorder::Begin(String i_path, uint16_t i_w, uint16_t i_h, uint16_t i_fps) {
  xSemaphoreTake(mutex, portMAX_DELAY);
  bool ret = false;

  errno = 0;
  if (true == recording) {
    SystemLog.AddEvent(LogLevel_Warning, F("[AVI] Already recording"));
  } else {
    file = SD_MMC.open(i_path.c_str(), "w+");  /* read too: ReadFrame() during the recording */
    int err = errno;
    path = i_path;
    if (!file) {
      frameCount = 0;
      FreeIndex();  /* the frames of the previous recording belong to another path */
      SetError(AviError_Create, err);
    } else {
      width = i_w;
      height = i_h;
      fps = (i_fps > 0) ? i_fps : 10;
      frameCount = 0;
      moviBytes = 0;
      maxFrameLen = 0;
      FreeIndex();
      indexOk = true;
      if (true == WriteHeader()) {
        lastError = AviError_None;
        lastErrno = 0;
        recording = true;
        ret = true;
        SystemLog.AddEvent(LogLevel_Info, F("[AVI] Recording started: "), i_path);
      } else {
        err = errno;
        file.close();
        SD_MMC.remove(i_path.c_str());  /* no empty file in the list */
        FreeIndex();
        SetError(AviError_Write, err);
      }
    }
  }

  xSemaphoreGive(mutex);
  return ret;
}

/**
   @brief Append one JPEG frame as a '00dc' chunk and patch the header.
*/
bool AviRecorder::AddFrame(const uint8_t *i_jpeg, size_t i_len) {
  if ((false == recording) || (i_jpeg == NULL) || (i_len == 0)) {
    return false;
  }

  xSemaphoreTake(mutex, portMAX_DELAY);
  bool ret = false;

  if (true == recording) {
    uint8_t chunkHdr[8];
    put_4cc(chunkHdr, "00dc");
    put_u32(chunkHdr + 4, (uint32_t)i_len);

    errno = 0;
    file.seek(AVI_HEADER_SIZE + moviBytes);
    size_t w1 = file.write(chunkHdr, 8);
    size_t w2 = file.write(i_jpeg, i_len);

    /* AVI chunks are word-aligned: pad odd-length frames with one 0 byte */
    size_t pad = (i_len & 1) ? 1 : 0;
    if (pad) {
      uint8_t z = 0;
      file.write(&z, 1);
    }

    bool written = (w1 == 8) && (w2 == i_len);
    int err = errno;
    if (true == written) {
      /* the data can be still in the buffer, see WriteHeader() */
      errno = 0;
      file.flush();
      err = errno;
      written = (file.size() >= (AVI_HEADER_SIZE + moviBytes + 8 + i_len + pad));
    }

    if (true == written) {
      RememberFrame((uint32_t)i_len);  /* before frameCount++: stores at [frameCount] */
      if (i_len > maxFrameLen) {
        maxFrameLen = (uint32_t)i_len;
      }
      moviBytes += 8 + i_len + pad;
      frameCount++;
      PatchHeader();
      ret = true;
    } else {
      file.close();
      recording = false;
      FreeIndex();
      SetError(AviError_Write, err);
    }
  }

  xSemaphoreGive(mutex);
  return ret;
}

/**
   @brief Finish the recording and close the file.
*/
bool AviRecorder::End() {
  xSemaphoreTake(mutex, portMAX_DELAY);
  bool ret = false;

  if (true == recording) {
    PatchHeader();
    bool indexed = WriteIndex();
    file.flush();
    file.close();
    recording = false;
    ret = true;
    SystemLog.AddEvent(LogLevel_Info, "[AVI] Recording stopped: " + path + " (" + String(frameCount) + " frames, " + (indexed ? "indexed" : "no index") + ")");
  }

  xSemaphoreGive(mutex);
  return ret;
}

bool AviRecorder::IsRecording() {
  return recording;
}

uint32_t AviRecorder::GetFrameCount() {
  return frameCount;
}

String AviRecorder::GetPath() {
  return path;
}

/**
   @brief Frames that can be shown on the web page. The frame-size table is
          needed to find them, it is in RAM until the next recording or restart.
*/
uint32_t AviRecorder::GetPlayableFrames() {
  return (true == indexOk) ? frameCount : 0;
}

/**
   @brief Read one JPEG frame of the running recording, or of the last one. The
          running recording is read through the same open file, every write seeks
          to its own position first.
   @param i_frame   - frame number from 0
   @param o_buf     - JPEG in PSRAM, the caller releases it with heap_caps_free()
   @param o_len     - length of the JPEG
   @param i_timeout - maximum waiting for the end of a frame write [ms]
   @return true if the frame was read
*/
bool AviRecorder::ReadFrame(uint32_t i_frame, uint8_t **o_buf, size_t *o_len, uint32_t i_timeout) {
  *o_buf = NULL;
  *o_len = 0;
  if (pdTRUE != xSemaphoreTake(mutex, pdMS_TO_TICKS(i_timeout))) {
    return false;
  }

  if ((true == indexOk) && (frameSizes != NULL) && (i_frame < frameCount)) {
    uint32_t offset = AVI_HEADER_SIZE + 8;
    for (uint32_t i = 0; i < i_frame; i++) {
      offset += 8 + frameSizes[i] + (frameSizes[i] & 1);
    }

    const size_t len = frameSizes[i_frame];
    uint8_t *buf = (uint8_t *)heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    File f = (true == recording) ? file : SD_MMC.open(path.c_str(), FILE_READ);
    if ((buf != NULL) && f && f.seek(offset) && (f.read(buf, len) == len) && (buf[0] == 0xFF) && (buf[1] == 0xD8)) {
      *o_buf = buf;
      *o_len = len;
    } else {
      heap_caps_free(buf);
      SystemLog.AddEvent(LogLevel_Warning, F("[AVI] Failed to read frame: "), String(i_frame));
    }
    if (false == recording) {
      f.close();
    }
  }

  xSemaphoreGive(mutex);
  return (*o_buf != NULL);
}

/**
   @brief Delete the oldest video in the timelapse folder. The name has the date and time, the smallest name is the oldest video.
          The current (or last) recording and the newest video are never deleted, other files are ignored. The mutex is held: no
          recording can start or write in the meantime.
   @param o_name - full path of the deleted video, empty = there is nothing to delete
   @param o_size - size of the deleted video [B]
   @return true if a video was deleted
*/
bool AviRecorder::DeleteOldest(String *o_name, uint32_t *o_size) {
  *o_name = "";
  *o_size = 0;
  bool ret = false;
  const String prefix = String(TIMELAPS_PHOTO_FOLDER) + "/" + TIMELAPS_VIDEO_PREFIX;

  xSemaphoreTake(mutex, portMAX_DELAY);
  File dir = SD_MMC.open(TIMELAPS_PHOTO_FOLDER);
  if (dir && (true == dir.isDirectory())) {
    String oldest = "";
    String newest = "";
    bool isDir = false;
    for (String name = dir.getNextFileName(&isDir); name.length() > 0; name = dir.getNextFileName(&isDir)) {
      if ((true == isDir) || (false == name.startsWith(prefix)) || (false == name.endsWith(TIMELAPS_VIDEO_SUFFIX))) {
        continue;
      }
      if (name > newest) {
        newest = name;
      }
      if ((name != path) && ((oldest.length() == 0) || (name < oldest))) {
        oldest = name;
      }
    }
    dir.close();

    if ((oldest.length() > 0) && (oldest != newest)) {
      File f = SD_MMC.open(oldest.c_str(), FILE_READ);
      if (f) {
        *o_size = f.size();
        f.close();
      }
      *o_name = oldest;
      ret = SD_MMC.remove(oldest.c_str());
    }
  }
  xSemaphoreGive(mutex);
  return ret;
}

static volatile bool cleanEnabled = false;  ///< automatic deletion of the oldest videos
static bool cleanLoaded = false;            ///< cleanEnabled is loaded from the configuration
static bool cleanFailed = false;            ///< deleting does not help (card error), no more deleting until the restart
static bool cleanNothing = false;           ///< the message "nothing to delete" is already in the log

bool Timelapse_GetClean() {
  if (false == cleanLoaded) {
    cleanEnabled = SystemConfig.LoadTimelapseClean();
    cleanLoaded = true;
  }
  return cleanEnabled;
}

void Timelapse_SetClean(bool i_data) {
  cleanEnabled = i_data;
  cleanLoaded = true;
  SystemConfig.SaveTimelapseClean(i_data);
  SystemLog.AddEvent(LogLevel_Info, F("[AVI] Automatic deletion of old videos: "), String(i_data ? "enabled" : "disabled"));
}

/**
   @brief Delete the oldest videos when the card is almost full. Called periodically from the task of the SD card.
*/
void Timelapse_CleanCard() {
  if ((false == Timelapse_GetClean()) || (true == cleanFailed) || (false == SystemLog.GetCardDetectedStatus())) {
    return;
  }

  /* both are 0 after a read error, then nothing is deleted */
  const uint64_t total = SD_MMC.totalBytes();
  uint64_t used = SD_MMC.usedBytes();
  if ((0 == total) || (0 == used) || (used > total)) {
    return;
  }
  const uint64_t start = min((uint64_t)TIMELAPS_CLEAN_START_MB * 1024 * 1024, total / 16);
  const uint64_t stop = min((uint64_t)TIMELAPS_CLEAN_STOP_MB * 1024 * 1024, total / 8);
  if ((total - used) >= start) {
    cleanNothing = false;
    return;
  }

  for (uint8_t i = 0; (i < TIMELAPS_CLEAN_MAX_FILES) && ((total - used) < stop) && (true == cleanEnabled); i++) {
    String name;
    uint32_t size = 0;
    esp_task_wdt_reset();
    if (false == TimelapseAvi.DeleteOldest(&name, &size)) {
      if (name.length() > 0) {
        cleanFailed = true;
        SystemLog.AddEvent(LogLevel_Error, F("[AVI] SD card almost full, cannot delete the old video: "), name);
      } else if (false == cleanNothing) {
        cleanNothing = true;
        SystemLog.AddEvent(LogLevel_Warning, F("[AVI] SD card almost full, there is no old video to delete"));
      }
      return;
    }
    SystemLog.AddEvent(LogLevel_Warning, "[AVI] SD card almost full, old video deleted: " + name + " (" + String(size / 1024) + " KB)");

    /* a card with errors: do not delete all videos when the free space does not grow. Other files can be written meanwhile, so only for a larger video */
    const uint64_t before = used;
    used = SD_MMC.usedBytes();
    if ((0 == used) || (used > total)) {
      return;
    }
    if ((size > (8UL * 1024 * 1024)) && (used >= before)) {
      cleanFailed = true;
      SystemLog.AddEvent(LogLevel_Error, F("[AVI] Deleting old videos does not free the SD card, stopped until the restart. Check the card"));
      return;
    }
  }
}

#endif // ENABLE_TIMELAPSE_VIDEO
/* EOF */
