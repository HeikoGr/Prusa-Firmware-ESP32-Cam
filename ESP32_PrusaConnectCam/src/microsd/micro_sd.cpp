/**
   @file micro_sd.cpp

   @brief library for communication with micro-SD card

   @author Miroslav Pivovarsky
   Contact: miroslav.pivovarsky@gmail.com

   @bug: no know bug
*/

#include "micro_sd.h"
#include <esp_vfs_fat.h>
#include "../logging/log.h"  // SystemLog (for boot-log-visible SD diagnostics)

/**
   @brief Constructor
   @param none
   @return none
*/
MicroSd::MicroSd() {
  CardDetected = false;
  DetectAfterBoot = false;
  CardMountFailed = false;
  CardFormatting = false;
  sdCardMutex = xSemaphoreCreateRecursiveMutex();
}

/**
   @brief Take the recursive mutex for SD card
   @param none
   @return none
*/
void MicroSd::SdLock() {
  xSemaphoreTakeRecursive(sdCardMutex, portMAX_DELAY);
}

/**
   @brief Give the recursive mutex for SD card
   @param none
   @return none
*/
void MicroSd::SdUnlock() {
  xSemaphoreGiveRecursive(sdCardMutex);
}

/**
   @brief Reinit micro SD card
   @param bool - print messages to the console
   @return none
*/
void MicroSd::ReinitCard(bool i_verbose) {
  SdLock();
  if (true == i_verbose) {
    Serial.println(F("Reinit micro SD card!"));
    Serial.println(F("Deinit micro SD card"));
  }
  SD_MMC.end();
  delay(50);
  if (true == i_verbose) {
    Serial.println(F("Init micro SD card"));
  }
  InitSdCard(i_verbose);
  SdUnlock();
}

/**
   @brief Deinit micro SD card
   @param none
   @return none
*/
void MicroSd::DeinitSdCard() {
  SdLock();
  SD_MMC.end();
  CardDetected = false;
  ResetCardUsedStatus();
  SdUnlock();
}

/* the format function of ESP-IDF needs the card structure, it is a protected member of the SD_MMC class */
struct SdMmcAccess : public fs::SDMMCFS {
  static sdmmc_card_t *GetCard(fs::SDMMCFS &i_sd) {
    return i_sd.*(&SdMmcAccess::_card);
  }
};

/**
   @brief Format the SD card to FAT32, ALL FILES on it are lost. Also for a card with a damaged file system, which can not be mounted.
          It can take a minute and holds the card mutex: call it only from a task without the watchdog.
   @return bool - true if the card is formatted and mounted
*/
bool MicroSd::FormatCard() {
  CardFormatting = true;  /* the logger does not wait for the mutex */
  SdLock();
  const bool mounted = CardDetected;
  CardDetected = false;  /* other tasks do not use the card during formatting */
  bool ok = false;
  const uint32_t start = millis();

  SystemLog.AddEvent(LogLevel_Warning, F("SD: formatting of the card started"));
  SystemLog.LogCloseFile();
  if (file) {
    file.close();
  }

  sdmmc_card_t *card = SdMmcAccess::GetCard(SD_MMC);
  if ((true == mounted) && (NULL != card)) {
    esp_vfs_fat_mount_config_t cfg = {};
    cfg.format_if_mount_failed = false;
    cfg.max_files = 5;                      /* the same as in SD_MMC.begin() */
    cfg.allocation_unit_size = (SD_MMC.cardSize() > (32ULL * 1024 * 1024 * 1024)) ? (64 * 1024) : (32 * 1024);
    esp_err_t err = esp_vfs_fat_sdcard_format_cfg(SD_CARD_MOUNT_POINT, card, &cfg);
    ok = (ESP_OK == err) && (0 != SD_MMC.totalBytes());
    if (false == ok) {
      SystemLog.AddEvent(LogLevel_Error, F("SD: formatting failed: "), String(esp_err_to_name(err)));
    }
  } else {
    /* the card can not be mounted: SD_MMC formats it during the mount */
    const int freq[] = {SD_INIT_FREQ_KHZ, SD_INIT_FREQ_FALLBACK_KHZ};
    for (uint8_t i = 0; (i < 2) && (false == ok); i++) {
      SD_MMC.end();
      delay(100);
      SD_MMC.setPins(SD_PIN_CLK, SD_PIN_CMD, SD_PIN_DATA0);
      ok = (true == SD_MMC.begin(SD_CARD_MOUNT_POINT, true, true, freq[i])) && (CARD_NONE != SD_MMC.cardType());
    }
    if (false == ok) {
      SystemLog.AddEvent(LogLevel_Error, F("SD: formatting failed, the card is not responding"));
    }
  }

  CardDetected = ok;
  CardMountFailed = !ok;
  if (true == ok) {
    DetectAfterBoot = true;
    CheckCardUsedStatus();
    SystemLog.AddEvent(LogLevel_Warning, "SD: card formatted, " + String((millis() - start) / 1000) + " s, free: " + String(CardFreeMB) + " MB");
  } else {
    ResetCardUsedStatus();  /* the logger task mounts the card again (hotplug) */
  }

  SdUnlock();
  CardFormatting = false;
  return ok;
}

/**
   @brief Whether FormatCard() is running
   @return bool
*/
bool MicroSd::GetCardFormatting() {
  return CardFormatting;
}

/**
   @brief Whether a card was present on the bus but its filesystem failed to
          mount (i.e. it looks corrupt and can be recovered by reformatting).
   @return bool
*/
bool MicroSd::GetCardMountFailed() {
  return CardMountFailed;
}

/**
 * @brief Open file
 * 
 * @param i_file - file
 * @param i_path - path and file name
 * @return true 
 * @return false 
 */
bool MicroSd::OpenFile(File *i_file, String i_path) {
    bool status = false;

  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.println("Opening file: " + i_path);
#endif

    if (SD_MMC.cardType() == CARD_NONE) {
        Serial.println("No SD card detected");
        CardDetected = false;
    } else {

      *i_file = SD_MMC.open(i_path.c_str(), FILE_APPEND);
      if (!*i_file) {
#if (true == CONSOLE_VERBOSE_DEBUG)
        Serial.println("Failed to open file");
#endif
        CardDetected = false;
      } else {
        status = true;
#if (true == CONSOLE_VERBOSE_DEBUG)
        Serial.println("File opened");
#endif
      }
    }
  }
  SdUnlock();
  return status;
}

/**
 * @brief Close file
 *
 * @param i_file - file
 */
void MicroSd::CloseFile(File *i_file) {
  SdLock();
  if (*i_file) {
    i_file->close();
  }
  SdUnlock();
}

/**
 * @brief Check if file is opened
 * 
 * @param i_file - file
 * @return true 
 * @return false 
 */
bool MicroSd::CheckOpenFile(File *i_file) {
  if (!*i_file) {
#if (true == CONSOLE_VERBOSE_DEBUG)    
    Serial.println(F("File not opened!"));
#endif
    return false;
  } else {
    return true;
  }
}

/**
   @brief Init SD card. And check, if is SD card inserted
   @param bool - print messages to the console
   @return none
*/
void MicroSd::InitSdCard(bool i_verbose) {
  SdLock();
  /* Start INIT Micro SD card */
  if (true == i_verbose) {
    Serial.println(F("Start init micro-SD Card"));
  }

  /* set SD card to 1-line/1-bit mode (XIAO ESP32-S3 Sense: CLK=7, CMD=9, D0=8) */
  /* https://github.com/espressif/arduino-esp32/blob/master/libraries/SD_MMC/src/SD_MMC.h */

  SD_MMC.setPins(SD_PIN_CLK, SD_PIN_CMD, SD_PIN_DATA0);

  CardDetected = false;
  bool mounted = false;

  /* i_verbose = false: periodic retry from the logger task (card removed or not inserted).
     Only a short attempt without messages, the full retry window is for the start of the MCU */
  const int attempts = (true == i_verbose) ? SD_INIT_RETRY_COUNT : 2;
  const int highfreq_attempts = (true == i_verbose) ? SD_INIT_HIGHFREQ_ATTEMPTS : 1;

  /* Log the SD pin map once so it is visible in the boot log */
  if (true == i_verbose) SystemLog.AddEvent(LogLevel_Info, "SD pins (1-bit) CLK/CMD/D0: " + String(SD_PIN_CLK) + "/" + String(SD_PIN_CMD) + "/" + String(SD_PIN_DATA0));

  /* Let the card power up before the first access. In the fast early-boot path
     the card is not yet ready; an isolated test that waits ~3 s mounts fine at
     every clock, so give it time and retry over a several-second window. */
  if (true == i_verbose) delay(SD_INIT_SETTLE_MS);

  for (int attempt = 1; (attempt <= attempts) && (false == mounted); attempt++) {
    int freq_khz = (attempt <= highfreq_attempts) ? SD_INIT_FREQ_KHZ : SD_INIT_FREQ_FALLBACK_KHZ;
    if (true == i_verbose) SystemLog.AddEvent(LogLevel_Info, "SD mount attempt " + String(attempt) + "/" + String(SD_INIT_RETRY_COUNT) + " at " + String(freq_khz) + " kHz (1-bit)");

    /* fully tear down and re-assert pins before every attempt (matches the
       known-good isolated test sequence) */
    SD_MMC.end();
    delay(50);
    SD_MMC.setPins(SD_PIN_CLK, SD_PIN_CMD, SD_PIN_DATA0);

    if (SD_MMC.begin(SD_CARD_MOUNT_POINT, true, SD_INIT_FORMAT_IF_FAILED, freq_khz)) {
      mounted = true;
      SystemLog.AddEvent(LogLevel_Info, "SD mounted at " + String(freq_khz) + " kHz");
    } else {
      /* cardType() after a failed mount: CARD_NONE(0) => card not responding on
         the bus (pins/clock/hardware); otherwise the FAT mount failed */
      if (true == i_verbose) SystemLog.AddEvent(LogLevel_Warning, "SD mount failed, cardType=" + String((int)SD_MMC.cardType()));
      delay(SD_INIT_RETRY_DELAY_MS);
    }
  }

  if (false == mounted) {
    /* distinguish "card present but filesystem corrupt" from "no card / not
       responding": cardType() != CARD_NONE means the card answered on the bus
       but the FAT could not be mounted -> corruption the user can recover from
       with the web "Format SD card" button (no Windows needed). */
    if (SD_MMC.cardType() != CARD_NONE) {
      CardMountFailed = true;
      if (true == i_verbose) SystemLog.AddEvent(LogLevel_Error, F("SD card present but filesystem could NOT be mounted - likely corrupt. Use 'Format SD card' on the System page to fix it."));
    } else {
      if (true == i_verbose) SystemLog.AddEvent(LogLevel_Error, F("SD Card Mount Failed after all attempts (no card / not responding on the bus)"));
    }
    CardDetected = false;
    ResetCardUsedStatus();
    SdUnlock();
    return;
  }
  CardMountFailed = false;

  /* check microSD card and card type */
  uint8_t cardType = SD_MMC.cardType();
  if (cardType == CARD_NONE) {
    if (true == i_verbose) {
      Serial.println(F("No SD_MMC card attached"));
    }
    CardDetected = false;
    ResetCardUsedStatus();
    SdUnlock();
    return;
  }

  /* print card type */
  if (true == i_verbose) {
    Serial.print(F("Found card. Card Type: "));
    if (cardType == CARD_MMC) {
      Serial.println(F("MMC"));
    } else if (cardType == CARD_SD) {
      Serial.println(F("SDSC"));
    } else if (cardType == CARD_SDHC) {
      Serial.println(F("SDHC"));
    } else {
      Serial.println(F("UNKNOWN"));
    }
  }

  CardDetected = true;
  DetectAfterBoot = true;

  /* calculation card size */
  CheckCardUsedStatus();
  SdUnlock();
}

/**
   @brief List directory on the micro SD card
   @param fs::FS - card
   @param String - Directory name
   @param uint8_t - levels
   @return none
*/
void MicroSd::ListDir(fs::FS &fs, String DirName, uint8_t levels) {
  SdLock();
  if (true == CardDetected) {
    Serial.printf("Listing directory: %s\n", DirName.c_str());

    File root = fs.open(DirName.c_str());
    if (!root) {
      Serial.println(F("Failed to open directory"));
      SdUnlock();
      return;
    }
    if (!root.isDirectory()) {
      Serial.println(F("Not a directory"));
      SdUnlock();
      return;
    }

    File file = root.openNextFile();
    while (file) {
      if (file.isDirectory()) {
        Serial.print(F("  DIR : "));
        Serial.println(file.name());
        if (levels) {
          ListDir(fs, file.path(), levels - 1);
        }
      } else {
        Serial.print(F("  FILE: "));
        Serial.print(file.name());
        Serial.print(F("  SIZE: "));
        Serial.println(file.size());
      }
      file = root.openNextFile();
    }
  }
  SdUnlock();
}

/**
   @brief Check directory on the micro SD card
   @param fs::FS - card
   @param String - dir name
   @return bool - status
*/
bool MicroSd::CheckDir(fs::FS &fs, String path) {
  bool status = false;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Checking Dir: %s... ", path.c_str());
#endif

    if (fs.exists(path.c_str())) {
      status = true;
    }

  }
  SdUnlock();
  return status;
}

/**
   @brief List directory on the micro SD card
   @param fs::FS - card
   @param String - dir name
   @return bool - status
*/
bool MicroSd::CreateDir(fs::FS &fs, String path) {
  bool status = false;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Creating Dir: %s... ", path.c_str());
#endif

    if (fs.mkdir(path.c_str())) {
      status = true;
    }

#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.println((status == true) ? "Created" : "Failed");
#endif
  }
  SdUnlock();
  return status;
}

/**
   @brief remove directory on the micro SD card
   @param fs::FS - card
   @param String - dir name
   @return bool - status
*/
bool MicroSd::RemoveDir(fs::FS &fs, String path) {
  bool status = false;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Removing Dir: %s... ", path.c_str());
#endif

    if (fs.rmdir(path.c_str())) {
      status = true;
    }

#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.println((status == true) ? "Removed" : "Failed");
#endif
  }
  SdUnlock();
  return status;
}

/**
   @brief Read file and print data to console
   @param fs::FS - card
   @param String - file name
   @return none
*/
void MicroSd::ReadFileConsole(fs::FS &fs, String path) {
  SdLock();
  if (true == CardDetected) {
    Serial.printf("Reading file: %s\n", path.c_str());

    File file = fs.open(path.c_str());
    if (!file) {
      Serial.println(F("Failed to open file for reading"));
      SdUnlock();
      return;
    }

    Serial.print(F("Read from file: "));
    while (file.available()) {
      Serial.write(file.read());
    }
  }
  SdUnlock();
}

/**
   @brief Write message to file
   @param fs::FS - card
   @param String - file name
   @param String - message
   @return bool - status
*/
bool MicroSd::WriteFile(fs::FS &fs, String path, String message) {
  bool status = false;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Writing file: %s... ", path.c_str());
#endif

    File file = fs.open(path.c_str(), FILE_WRITE);
    if (!file) {
#if (true == CONSOLE_VERBOSE_DEBUG)
      Serial.printf("Failed to open file for writing");
#endif
    } else {
      if (file.print(message.c_str())) {
        status = true;
      }

#if (true == CONSOLE_VERBOSE_DEBUG)
      Serial.println((status == true) ? "File written" : "Write Failed");
#endif
    }
  }
  SdUnlock();
  return status;
}

/**
   @brief Added text to end of file
   @param fs::FS - card
   @param String - file name
   @param String - message
   @return bool - status
*/
bool MicroSd::AppendFile(fs::FS &fs, String path, String message) {
  bool status = false;

  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Appending to file: %s... ", path.c_str());
#endif

    File file = fs.open(path.c_str(), FILE_APPEND);
    if (!file) {
#if (true == CONSOLE_VERBOSE_DEBUG)
      Serial.println("Failed to open file for appending");
#endif
      CardDetected = false;
    } else {
      if (file.print(message.c_str())) {
        status = true;
      } 

#if (true == CONSOLE_VERBOSE_DEBUG)
      Serial.println((status == true) ? "Message appended" : "Append Failed");
#endif
    }
  }
  SdUnlock();
  return status;
}

/**
   @brief Added text to end of file
   @param File - file
   @param String - message
   @return bool - status
*/
bool MicroSd::AppendFile(File *i_file, String *i_msg) {
  /* take mutex */
  SdLock();
  bool status = false;

  /* check if card is corrupted */
  if (false == isCardCorrupted()) {
    SdUnlock();
    return false;
  }
  
  /* check if card is detected */
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Appending to file:");
#endif

    /* check if file is opened */
    if (!*i_file) {
      Serial.println("File not opened");
      CardDetected = false;

    } else {
      /* write to file */
      if (i_file->print(i_msg->c_str())) {
        if (*i_file) {
          i_file->flush();

          /* check if write was OK */
          if (!i_file->getWriteError()) {
#if (true == CONSOLE_VERBOSE_DEBUG)
            Serial.println("Write OK");
#endif
            status = true;

          } else {
            Serial.println(F("Failed write to file"));

          }
        } else {
          Serial.println(F("File not opened!"));

        }
      } else {
        Serial.println(F("Failed write to file!"));

      }
#if (true == CONSOLE_VERBOSE_DEBUG)
      Serial.println((status == true) ? "Message appended" : "Append Failed");
#endif
    }
  }

  /* give mutex */
  SdUnlock();
  return status;
}

/**
   @brief Rename file on the SD card
   @param fs::FS - card
   @param String - origin file name
   @param String - new file name
   @return bool - status
*/
bool MicroSd::RenameFile(fs::FS &fs, String path1, String path2) {
  bool status = false;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Renaming file %s to %s... ", path1.c_str(), path2.c_str());
#endif
    if (fs.rename(path1.c_str(), path2.c_str())) {
      status = true;
    }

#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.println((status == true) ? "File renamed" : "Rename Failed");
#endif
  }

  SdUnlock();
  return status;
}

/**
   @brief Delete file on the SD card
   @param fs::FS - card
   @param String - file name
   @return bool - status
*/
bool MicroSd::DeleteFile(fs::FS &fs, String path) {
  bool status = false;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Deleting file: %s... ", path.c_str());
#endif
    if (fs.remove(path.c_str())) {
      status = true;
    }

#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.println((status == true) ? "File deleted" : "Delete Failed");
#endif
  }

  SdUnlock();
  return status;
}

/**
   @brief Get file size in the kb
   @param fs::FS - card
   @param String - file name
   @return uint32_t - size
*/
uint32_t MicroSd::GetFileSize(fs::FS &fs, String path) {
  uint32_t ret = 0;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("Getting file size: %s... ", path.c_str());
#endif
    File file = fs.open(path.c_str(), FILE_APPEND);
    if (!file) {
#if (true == CONSOLE_VERBOSE_DEBUG)
      Serial.println("Failed to open file for appending");
#endif
      SdUnlock();
      return 0;
    }

    ret = file.size() / 1024; /* convert from bytes to kb */
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf(" File size: %d\n ", ret);
#endif
  }

  SdUnlock();
  return ret; /* kb*/
}

/**
   @brief Get file size in bytes, without creating the file
   @param fs::FS - card
   @param String - file name
   @return int32_t - size [B], -1 = card not detected or file not found
*/
int32_t MicroSd::GetFileSizeBytes(fs::FS &fs, String path) {
  int32_t ret = -1;
  SdLock();
  if (true == CardDetected) {
    File file = fs.open(path.c_str(), FILE_READ);
    if (file) {
      ret = (int32_t)file.size();
      file.close();
    }
  }
  SdUnlock();
  return ret;
}

/**
   @brief Read part of the file. The file is opened only during this read under the mutex for SD card, so the card can be unmounted between two reads
   @param fs::FS - card
   @param String - file name
   @param size_t - offset in the file
   @param uint8_t * - output buffer
   @param size_t - maximum length for read
   @return size_t - read bytes, 0 = end of file or error
*/
size_t MicroSd::ReadFilePart(fs::FS &fs, String path, size_t i_offset, uint8_t *o_buf, size_t i_max_len) {
  size_t ret = 0;
  SdLock();
  if (true == CardDetected) {
    File file = fs.open(path.c_str(), FILE_READ);
    if (file) {
      if (true == file.seek(i_offset)) {
        ret = file.read(o_buf, i_max_len);
      }
      file.close();
    }
  }
  SdUnlock();
  return ret;
}

/**
   @brief Check file count with partial match
   @param fs::FS - card
   @param String - dir name
   @param String - file name
   @return int16_t - count
*/
uint16_t MicroSd::FileCount(fs::FS &fs, String DirName, String FileName) {
  uint16_t FileCount = 0;
  SdLock();
  if (true == CardDetected) {
#if (true == CONSOLE_VERBOSE_DEBUG)
    Serial.printf("File name count: %s\n", DirName.c_str());
#endif

    File root = fs.open(DirName.c_str());
    if (!root) {
      Serial.println(F("Failed to open directory"));
      SdUnlock();
      return 0;
    }
    if (!root.isDirectory()) {
      Serial.println(F("Not a directory"));
      SdUnlock();
      return 0;
    }

    File file = root.openNextFile();
    while (file) {
      if (!file.isDirectory()) {
#if (true == CONSOLE_VERBOSE_DEBUG)
        Serial.print("  FILE: ");
        Serial.print(file.name());
        Serial.print("  SIZE: ");
        Serial.print(file.size());
#endif
        if (String(file.name()).indexOf(FileName) != -1) {
          FileCount++;
#if (true == CONSOLE_VERBOSE_DEBUG)
          Serial.print(" - MATCH");
#endif
        }
#if (true == CONSOLE_VERBOSE_DEBUG)
        Serial.println("");
#endif
      }
      file = root.openNextFile();
    }
  }

  SdUnlock();
  return FileCount;
}

/**
   @brief Remove files in directory
   @param fs::FS - card
   @param String - dir name
   @param int - max files
   @return bool - status
*/
bool MicroSd::RemoveFilesInDir(fs::FS &fs, String path, int maxFiles) {
  bool ret = false;
  SdLock();
  File dir = fs.open(path.c_str());
  if (!dir) {
    SdUnlock();
    return ret;
  }

  int fileCount = 0;
  File file = dir.openNextFile();
  while (file) {
    ret = true;
    String fileName = path + "/" + file.name();
    fs.remove(fileName.c_str());
    Serial.printf("Removing file: %s\n", fileName.c_str());
    fileCount++;
    if (fileCount >= maxFiles) {
      break;
    }
    file = dir.openNextFile();
  }

  /* close files before the mutex is released */
  file.close();
  dir.close();
  SdUnlock();
  return ret;
}


int MicroSd::CountFilesInDir(fs::FS &fs, String path) {
  SdLock();
  uint16_t file_count = FileCount(fs, path, "");
  SdUnlock();
  return file_count;
}

/**
   @brief Check card used status
   @param none
   @return bool - status
*/
void MicroSd::CheckCardUsedStatus() {
  SdLock();

  CardSizeMB = SD_MMC.cardSize()  / (1024 * 1024);
  CardTotalMB = SD_MMC.totalBytes() / (1024 * 1024);
  CardUsedMB = SD_MMC.usedBytes() / (1024 * 1024);
  CardFreeMB = CardSizeMB - CardUsedMB;
  /* card size is 0 when the card was removed */
  if (0 != CardSizeMB) {
    FreeSpacePercent = (CardFreeMB * 100) / CardSizeMB;
    UsedSpacePercent = 100 - FreeSpacePercent;
  } else {
    FreeSpacePercent = 0;
    UsedSpacePercent = 0;
  }

#if (true == CONSOLE_VERBOSE_DEBUG)
  Serial.printf("Card size: %d MB, Total: %d MB, Used: %d MB, Free: %d GB, Free: %d %% \n", CardSizeMB, CardTotalMB, CardUsedMB, CardFreeMB, FreeSpacePercent);
#endif
  SdUnlock();
}

/**
   @brief Reset card used status (size, used and free space). Without the card, the web page does not show the values of the last card
   @param none
   @return none
*/
void MicroSd::ResetCardUsedStatus() {
  CardSizeMB = 0;
  CardTotalMB = 0;
  CardUsedMB = 0;
  CardFreeMB = 0;
  FreeSpacePercent = 0;
  UsedSpacePercent = 0;
}

/**
 * @brief Function to check if card is corrupted
 * 
 * @return true 
 * @return false 
 */
bool MicroSd::isCardCorrupted() {
  bool ret = true;
  SdLock();
  if (true == CardDetected) {
    /* Lightweight presence check ONLY. This runs on every SD log append, so it
       must not do any expensive I/O. The previous version called
       SD_MMC.usedBytes() (and cardSize()) here, which walks the whole FAT -
       seconds on a large / near-full card, and worse at the lower SD clock -
       and was stalling the async web server whenever verbose logging (which
       writes every web request to the SD log) was enabled.
       cardType() just returns the cached type from the mounted card, no bus
       scan. Free space is tracked separately by CheckCardUsedStatus(), and a
       full card / write error is caught by the file.getWriteError() check in
       AppendFile(). */
    if (SD_MMC.cardType() == CARD_NONE) {
      Serial.println(F("No card detected!"));
      CardDetected = false;
      ret = false;
    }
  } else {
    ret = false;
  }

  SdUnlock();
  return ret;
}

/**
   @brief Write picture to the SD card
   @param fs::FS - card
   @param String - file name
   @return String - data
*/  
bool MicroSd::WritePicture(String i_PhotoName, uint8_t *i_PhotoData, size_t i_PhotoLen) {
#if (true == CONSOLE_VERBOSE_DEBUG)  
  Serial.println(f("WritePicture"));
#endif
  bool ret_stat = false;

  SdLock();
  File file = SD_MMC.open(i_PhotoName, FILE_WRITE);

  if (file) {
    size_t ret = 0;

    ret = file.write(i_PhotoData, i_PhotoLen);
    if (ret != i_PhotoLen) {
      Serial.println(F("Failed. Error while writing to file"));
    } else {
      Serial.printf("Saved as %s\n", i_PhotoName.c_str());
      ret_stat = true;
    }
    file.close();
  } else {
    Serial.printf("Failed. Could not open file: %s\n", i_PhotoName.c_str());
  }
  SdUnlock();

 return ret_stat;
}

/**
   @brief Write picture to the SD card with EXIF data
   @param fs::FS - card
   @param String - file name
   @param uint8_t - data
   @param size_t - data length
   @param const uint8_t - EXIF data
   @param size_t - EXIF data length
   @return bool - status
*/
bool MicroSd::WritePicture(String i_PhotoName, uint8_t *i_PhotoData, size_t i_PhotoLen, const uint8_t *i_PtohoExif, size_t i_PhotoExifLen) {

#if (true == CONSOLE_VERBOSE_DEBUG)  
  Serial.println(F("WritePicture EXIF"));
#endif
  bool ret_stat = false;

  SdLock();
  File file = SD_MMC.open(i_PhotoName, FILE_WRITE);

  if (file) {
    size_t ret = 0;

    ret = file.write(i_PtohoExif, i_PhotoExifLen);
    ret += file.write(i_PhotoData, i_PhotoLen);
    if (ret != (i_PhotoLen + i_PhotoExifLen)) {
#if (true == CONSOLE_VERBOSE_DEBUG)        
      Serial.println(F("Failed. Error while writing to file"));
#endif
      ret_stat = false;
    } else {
#if (true == CONSOLE_VERBOSE_DEBUG)  
      Serial.printf("Saved as %s\n", i_PhotoName.c_str());
#endif
      ret_stat = true;
    }
    file.close();
  } else {
#if (true == CONSOLE_VERBOSE_DEBUG)  
    Serial.printf("Failed. Could not open file: %s\n", i_PhotoName.c_str());
#endif
    ret_stat = false;
  }
  SdUnlock();

 return ret_stat;
}

/**
   @brief Set card detected status, without mount/unmount of the card
   @param bool - status
   @return none
*/
void MicroSd::SetCardDetectedStatus(bool i_data) {
  SdLock();
  CardDetected = i_data;
  if (false == i_data) {
    ResetCardUsedStatus();
  }
  SdUnlock();
}

/**
   @brief Get card detected status
   @param none
   @return bool - status
*/
bool MicroSd::GetCardDetectedStatus() {
  return CardDetected;
}

/**
   @brief Get card size
   @param none
   @return uint16_t - size
*/
uint16_t MicroSd::GetCardSizeMB() {
  return CardSizeMB;
}

/**
   @brief Get card detect after boot
   @param none
   @return bool - status
*/
bool MicroSd::GetCardDetectAfterBoot() {
  return DetectAfterBoot;
}

/**
   @brief Get card total MB
   @param none
   @return uint16_t - size
*/
uint16_t MicroSd::GetCardTotalMB() {
  return CardTotalMB;
}

/**
   @brief Get card used MB
   @param none
   @return uint16_t - size
*/
uint16_t MicroSd::GetCardUsedMB() {
  return CardUsedMB;
}

/**
   @brief Get card free MB
   @param none
   @return uint16_t - size
*/
uint16_t MicroSd::GetCardFreeMB() {
  return CardFreeMB;
}

/**
   @brief Get free space percent
   @param none
   @return uint8_t - percent
*/
uint8_t MicroSd::GetFreeSpacePercent() {
  return FreeSpacePercent;
}

/**
   @brief Get used space percent
   @param none
   @return uint8_t - percent
*/
uint8_t MicroSd::GetUsedSpacePercent() {
  return UsedSpacePercent;
}

/* EOF */