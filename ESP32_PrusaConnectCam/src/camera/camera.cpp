/**
   @file camera.cpp

   @brief Library for working with a camera

   @author Miroslav Pivovarsky
   Contact: miroslav.pivovarsky@gmail.com

   https://github.com/espressif/esp32-camera


   @bug: no know bug
*/
#include "camera.h"
#include "ov5640_af.h"
#include <Preferences.h>

#define CAM_PRESET_NS   "campreset"   ///< NVS namespace for the saved camera-settings preset
#define CAM_PTZ_NS      "camptz"      ///< NVS namespace for the persisted live zoom/pan/tilt

/* SCCB_Write16() from the esp32-camera driver (private sccb.h). The driver of the MEGA_CCM sensor has no set_reg() */
extern "C" int SCCB_Write16(uint8_t slv_addr, uint16_t reg, uint8_t data);

Camera SystemCamera(&SystemConfig, &SystemLog, FLASH_GPIO_NUM);

/**
   @brief Init camera constructor
   @param Configuration* - pointer to Configuration class
   @param Logs* - pointer to Logs class
   @param uint8_t - flash pin
   @return none
*/
Camera::Camera(Configuration* i_conf, Logs* i_log, int8_t i_FlashPin) {
  config = i_conf;
  log = i_log;

  CameraFlashPin = i_FlashPin;
  StreamClients = 0;
  FrameBufferHeld = false;
  MegaCcmSensor = false;
  FrameSizeSupported = 0x7FF;  /* all frame sizes from the web, until the sensor is detected */
  frameBufferSemaphore = xSemaphoreCreateMutex();
  streamSemaphore = xSemaphoreCreateMutex();
  StreamJpeg = NULL;
  StreamJpegSize = 0;
  StreamJpegLen = 0;
  StreamFrameId = 0;
  StreamFrameMicros = 0;

  StreamFrameSize = STREAM_FRAME_SIZE_PHOTO;
  SensorStreamSize = false;
  PhotoSettle = false;
  StreamSkipFrames = 0;
  StreamAverageFps = 0.0;
  StreamAverageSize = 0;
  memset(&PhotoFb, 0, sizeof(PhotoFb));
  PhotoFbSize = 0;
  PhotoExifBuf = NULL;
  PhotoExifBufSize = 0;
  PhotoId = 0;
  PhotoMillis = 0;

  PhotoExifData.header = NULL;
  PhotoExifData.len = 0;
  PhotoExifData.offset = 0;
  PhotoSending = false;
  ReinitRequest = false;
  CaptureRequest = false;
  LiveVideo = false;
  LiveVideoPending = false;
  LiveVideoPendingMillis = 0;
  PhotoFromLiveVideo = false;
  CameraCaptureFailedCounter = 0;
  zoom = 100;
  panPos = 50;
  tiltPos = 50;
}

/**
   @brief Init the camera module and set the camera configuration
   @param none
   @return none
*/
void Camera::Init() {
  log->AddEvent(LogLevel_Info, F("Init camera lib"));

#if (true == ENABLE_CAMERA_FLASH)
  log->AddEvent(LogLevel_Info, F("Init GPIO"));
#if (true == CAMERA_FLASH_PWM_CTRL)
  ledcAttach(FLASH_GPIO_NUM, FLASH_PWM_FREQ, FLASH_PWM_RESOLUTION);

#elif (true == CAMERA_FLASH_DIGITAL_CTRL)
  pinMode(FLASH_GPIO_NUM, OUTPUT);
  digitalWrite(FLASH_GPIO_NUM, LOW);
#endif
  SetFlashStatus(false);
#endif

  InitCameraModule();
  ApplyCameraCfg();
  GetCameraModel();
  InitAutofocus();
}

/**
   @brief Init OV5640 autofocus. Uploads the AF firmware to the sensor MCU
          when an OV5640 is detected. Other sensors (OV2640, OV3660, ...) have
          no AF MCU and are skipped.
   @param none
   @return none
*/
void Camera::InitAutofocus() {
#if (defined(ENABLE_OV5640_AUTOFOCUS) && (true == ENABLE_OV5640_AUTOFOCUS))
  if (sensor != NULL) {
    log->AddEvent(LogLevel_Info, F("Init autofocus, sensor PID: 0x"), String(sensor->id.PID, HEX));
    OV5640_LoadAfFirmware(sensor);  // internally checks the sensor PID
  }
#endif
}

/**
   @brief Focus once, for the tasks outside of the web server. Waits for the camera: the init of the camera (frame size, live video)
          releases the sensor of the driver
   @param none
   @return bool - true = command sent, false = no autofocus or error
*/
bool Camera::AutofocusSingle() {
  bool ret = false;
#if (defined(ENABLE_OV5640_AUTOFOCUS) && (true == ENABLE_OV5640_AUTOFOCUS))
  if (pdTRUE != xSemaphoreTake(frameBufferSemaphore, pdMS_TO_TICKS(10000))) {
    log->AddEvent(LogLevel_Warning, F("Autofocus: the camera is busy"));
    return false;
  }
  if (true == OV5640_AfAvailable()) {
    ret = OV5640_AfSingle();
    if (false == ret) {
      log->AddEvent(LogLevel_Warning, F("Autofocus command failed"));
    }
  }
  xSemaphoreGive(frameBufferSemaphore);
#endif
  return ret;
}

/**
   @brief Size of the JPEG frame buffer of the driver for TFrameSize. The default of the driver is width * height / 5, a photo with
          many details is bigger and it is lost (cam_hal: FB-OVF). MEGA_CCM has its own size, see InitCameraModule()
   @param none
   @return size_t - size [B], 0 = default of the driver
*/
size_t Camera::GetJpegBufferSize() {
#if (true == ENABLE_PSRAM)
  const size_t pixels = (size_t)resolution[TFrameSize].width * resolution[TFrameSize].height;
  const size_t size = min(pixels / 2, (size_t)CAMERA_JPEG_BUFFER_MAX);
  if ((size > (pixels / 5)) && (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > CAMERA_JPEG_BUFFER_MIN_PSRAM)) {
    return size;
  }
#endif
  return 0;
}

/**
   @brief Init the camera module
   @param none
   @return none
*/
void Camera::InitCameraModule() {
  log->AddEvent(LogLevel_Info, F("Init camera module"));
  /* Turn-off the 'brownout detector' */
#if (true == ENABLE_BROWN_OUT_DETECTION)
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
#endif
  esp_err_t err;

  CameraConfig.ledc_channel = LEDC_CHANNEL_0;
  CameraConfig.ledc_timer = LEDC_TIMER_0;
  CameraConfig.pin_d0 = Y2_GPIO_NUM;
  CameraConfig.pin_d1 = Y3_GPIO_NUM;
  CameraConfig.pin_d2 = Y4_GPIO_NUM;
  CameraConfig.pin_d3 = Y5_GPIO_NUM;
  CameraConfig.pin_d4 = Y6_GPIO_NUM;
  CameraConfig.pin_d5 = Y7_GPIO_NUM;
  CameraConfig.pin_d6 = Y8_GPIO_NUM;
  CameraConfig.pin_d7 = Y9_GPIO_NUM;
  CameraConfig.pin_xclk = XCLK_GPIO_NUM;
  CameraConfig.pin_pclk = PCLK_GPIO_NUM;
  CameraConfig.pin_vsync = VSYNC_GPIO_NUM;
  CameraConfig.pin_href = HREF_GPIO_NUM;
  CameraConfig.pin_sccb_sda = SIOD_GPIO_NUM;
  CameraConfig.pin_sccb_scl = SIOC_GPIO_NUM;
  CameraConfig.pin_pwdn = PWDN_GPIO_NUM;
  CameraConfig.pin_reset = RESET_GPIO_NUM;
#if (defined(ENABLE_OV5640_AUTOFOCUS) && (true == ENABLE_OV5640_AUTOFOCUS))
  CameraConfig.xclk_freq_hz = 16000000;       // 16 MHz - recommended for OV5640, also fine for OV2640/OV3660
#else
  CameraConfig.xclk_freq_hz = 15000000;       // or 3000000; 16500000; 20000000
#endif
  CameraConfig.pixel_format = PIXFORMAT_JPEG; /* YUV422,GRAYSCALE,RGB565,JPEG */

  /* OV2640
    FRAMESIZE_QVGA (320 x 240)
    FRAMESIZE_CIF (352 x 288)
    FRAMESIZE_VGA (640 x 480)
    FRAMESIZE_SVGA (800 x 600)
    FRAMESIZE_XGA (1024 x 768)
    FRAMESIZE_SXGA (1280 x 1024)
    FRAMESIZE_UXGA (1600 x 1200)

    CAMERA_GRAB_WHEN_EMPTY - Fills buffers when they are empty. Less resources but first 'fb_count' frames might be old
    CAMERA_GRAB_LATEST     - Except when 1 frame buffer is used, queue will always contain the last 'fb_count' frames
  */

  CameraConfig.frame_size = TFrameSize;             /* FRAMESIZE_ + QVGA|CIF|VGA|SVGA|XGA|HD|SXGA|UXGA|FHD */
  CameraConfig.jpeg_quality = PhotoQuality;         /* 10-63 lower number means higher quality */
  CameraConfig.fb_count = 1;                        /* picture frame buffer alocation */
  CameraConfig.grab_mode = CAMERA_GRAB_LATEST;      /* CAMERA_GRAB_WHEN_EMPTY or CAMERA_GRAB_LATEST */
#if (true == ENABLE_PSRAM)
  CameraConfig.fb_location = CAMERA_FB_IN_PSRAM;    /* CAMERA_FB_IN_PSRAM or CAMERA_FB_IN_DRAM  */
#else
  CameraConfig.fb_location = CAMERA_FB_IN_DRAM;     /* CAMERA_FB_IN_PSRAM or CAMERA_FB_IN_DRAM  */
#endif
  
  if (CameraConfig.fb_location == CAMERA_FB_IN_DRAM) {
    log->AddEvent(LogLevel_Verbose, F("Camera frame buffer location: DRAM"));
  } else if (CameraConfig.fb_location == CAMERA_FB_IN_PSRAM) {
    log->AddEvent(LogLevel_Verbose, F("Camera frame buffer location: PSRAM"));
  } else {
    log->AddEvent(LogLevel_Verbose, F("Camera frame buffer location: Unknown"));
  }

  /* MEGA_CCM sends bigger JPEG frames than the driver buffer for the frame size (width * height / 5) and the photo is lost (cam_hal: FB-OVF).
     JPEG buffer 1 B per pixel, the JPEG from the sensor has up to ~0.7 B per pixel. The M5Stack demo uses buffer 2592 * 1944 for 5MP */
  if (true == MegaCcmSensor) {
    CameraConfig.jpeg_buffer_size = resolution[TFrameSize].width * resolution[TFrameSize].height;
  } else {
    CameraConfig.jpeg_buffer_size = GetJpegBufferSize();
    log->AddEvent(LogLevel_Verbose, F("Camera JPEG buffer (0 = default): "), String(CameraConfig.jpeg_buffer_size));
  }

  /* Camera init */
  err = esp_camera_init(&CameraConfig);

  /* OV2640 sometimes does not acknowledge the register write after the register 0x39 (SCCB_Write Failed, ret 259 or 264): in set_framesize() of the driver
     (ESP_ERR_CAMERA_FAILED_TO_SET_FRAME_SIZE) or in the software reset of the sensor in the probe (Camera probe failed, ESP_FAIL).
     The next init with the same frame size usually works, esp_camera_init() calls esp_camera_deinit() after the error */
  for (uint8_t i = 1; ((err == ESP_ERR_CAMERA_FAILED_TO_SET_FRAME_SIZE) || (err == ESP_FAIL)) && (i < CAMERA_INIT_ATTEMPTS); i++) {
    log->AddEvent(LogLevel_Warning, "Camera init failed. Error: " + String(err, HEX) + ", init again. Attempt: " + String(i + 1));
    delay(CAMERA_INIT_RETRY_DELAY);
    err = esp_camera_init(&CameraConfig);
  }

  /* the sensor does not support the frame size from the configuration (MEGA_CCM supports only some of them). Use the factory frame size, otherwise the MCU restarts after every start */
  if ((err == ESP_ERR_CAMERA_FAILED_TO_SET_FRAME_SIZE) && (FrameSize != FACTORY_CFG_FRAME_SIZE)) {
    log->AddEvent(LogLevel_Warning, F("Camera does not support frame size: "), String(FrameSize));
    FrameSize = FACTORY_CFG_FRAME_SIZE;
    TFrameSize = TransformFrameSizeDataType(FrameSize);
    config->SaveFrameSize(FrameSize);
    CameraConfig.frame_size = TFrameSize;
    if (false == MegaCcmSensor) {
      CameraConfig.jpeg_buffer_size = GetJpegBufferSize();
    }
    err = esp_camera_init(&CameraConfig);
  }

  /* first init with the MEGA_CCM sensor: init again with the bigger JPEG buffer */
  if ((err == ESP_OK) && (false == MegaCcmSensor) && (MEGA_CCM_PID == esp_camera_sensor_get()->id.PID)) {
    MegaCcmSensor = true;
    esp_camera_deinit();
    CameraConfig.jpeg_buffer_size = resolution[TFrameSize].width * resolution[TFrameSize].height;
    log->AddEvent(LogLevel_Info, F("Camera MEGA_CCM: init with JPEG buffer: "), String(CameraConfig.jpeg_buffer_size));
    err = esp_camera_init(&CameraConfig);
  }

  if (err != ESP_OK) {
    log->AddEvent(LogLevel_Warning, F("Camera init failed. Error: "), String(err, HEX));
    log->AddEvent(LogLevel_Warning, F("Reset ESP32-cam!"));
    log->LoggerFlush(LOGS_RESTART_FLUSH_TIMEOUT);
    ESP.restart();
  } 

  if (true == MegaCcmSensor) {
    MegaCcmSetup();
  }

  DetectFrameSizeSupported();
  LimitFrameSizeToSensor();
}

/**
   @brief Name of the detected camera sensor, e.g. "OV3660"
   @param none
   @return String - sensor name, empty when unknown
*/
String Camera::GetCameraName() {
  return CameraName;
}

/**
   @brief Frame sizes from the web supported by the sensor, the same rule as in the driver: frame size <= max_size of the sensor.
          MEGA_CCM supports only 320x240, 640x480, 1280x720, 1600x1200 and 1920x1080 (MegaCcmSetup())
   @param none
   @return none
*/
void Camera::DetectFrameSizeSupported() {
  sensor_t *s = esp_camera_sensor_get();
  camera_sensor_info_t *info = (NULL != s) ? esp_camera_sensor_get_info(&s->id) : NULL;

  if (true == MegaCcmSensor) {
    FrameSizeSupported = (1 << 0) | (1 << 2) | (1 << 6) | (1 << 7) | (1 << 8);
  } else if (NULL != info) {
    FrameSizeSupported = 0;
    for (uint8_t i = 0; i <= FRAME_SIZE_VALUE_MAX; i++) {
      if (TransformFrameSizeDataType(i) <= info->max_size) {
        FrameSizeSupported |= (1 << i);
      }
    }
  }
}

/**
   @brief Reduce the configured resolution to what the detected sensor supports.
          esp_camera_init() already did the same for the sensor itself; this keeps
          the size used for zoom, AVI and Prusa Connect in step. The saved value
          is left alone, so refitting the bigger camera restores its resolution.
   @param none
   @return none
*/
void Camera::LimitFrameSizeToSensor() {
  if ((FrameSize > FRAME_SIZE_VALUE_MAX) || (0 == (FrameSizeSupported & (1 << FrameSize)))) {
    /* biggest supported frame size, the values from the web are not sorted by size */
    uint8_t best = 0;
    uint32_t best_area = 0;
    for (uint8_t i = 0; i <= FRAME_SIZE_VALUE_MAX; i++) {
      framesize_t size = TransformFrameSizeDataType(i);
      uint32_t area = (uint32_t)resolution[size].width * resolution[size].height;
      if ((0 != (FrameSizeSupported & (1 << i))) && (area > best_area)) {
        best = i;
        best_area = area;
      }
    }
    FrameSize = best;
    TFrameSize = TransformFrameSizeDataType(best);
    log->AddEvent(LogLevel_Warning, "Resolution not supported by this camera. Using " + String(GetFrameSizeWidth()) + "x" + String(GetFrameSizeHeight()));
  }
  if (zoom > GetMaxZoom()) {
    zoom = GetMaxZoom();
  }
}

/**
   @brief Whether the sensor has the OV5640 register layout for image tuning
          (0x558x) and exposure/gain (0x350x). The OV3660 shares it. The OV2640
          has banked 8-bit registers, where these writes would hit unrelated
          settings.
   @param none
   @return bool
*/
bool Camera::HasOv5640StyleRegisters() {
  return (sensor != NULL) && ((OV5640_PID == sensor->id.PID) || (OV3660_PID == sensor->id.PID));
}

/**
   @brief Setup of the MEGA_CCM sensor (PY260, M5Stack Unit CamS3 5MP) after the driver init, same as the M5Stack demo for the sensor.
          Software reset with the delay, without the delay the old hardware version of the sensor does not send frames.
          The reset sets the default resolution 320x240, the resolution from the configuration is set in the sensor again.
          The sensor supports only 320x240, 640x480, 1280x720, 1600x1200 and 1920x1080 from the web.
   @param none
   @return none
*/
void Camera::MegaCcmSetup() {
  uint8_t slv_addr = esp_camera_sensor_get()->slv_addr;
  uint8_t resolution_reg = 0x01;  /* RESOLUTION_REG: 0x01 - 320x240, 0x02 - 640x480, 0x03 - 1280x720, 0x04 - 1600x1200, 0x05 - 1920x1080 */

  if (FRAMESIZE_VGA == TFrameSize) {
    resolution_reg = 0x02;
  } else if (FRAMESIZE_HD == TFrameSize) {
    resolution_reg = 0x03;
  } else if (FRAMESIZE_UXGA == TFrameSize) {
    resolution_reg = 0x04;
  } else if (FRAMESIZE_FHD == TFrameSize) {
    resolution_reg = 0x05;
  } else if (FRAMESIZE_QVGA != TFrameSize) {
    /* factory frame size is 320x240 */
    log->AddEvent(LogLevel_Warning, F("Camera does not support frame size: "), String(FrameSize));
    FrameSize = FACTORY_CFG_FRAME_SIZE;
    TFrameSize = TransformFrameSizeDataType(FrameSize);
    config->SaveFrameSize(FrameSize);
  }

  /* CAMERA_RST_REG 0x0102: 0, 100 ms, 1, 1 s for the sensor init. The reset sets the default values */
  int ret = SCCB_Write16(slv_addr, 0x0102, 0x00);
  delay(100);
  ret += SCCB_Write16(slv_addr, 0x0102, 0x01);
  delay(1000);
  ret += SCCB_Write16(slv_addr, 0x0120, 0x01);            /* PIXEL_FMT_REG: JPEG */
  ret += SCCB_Write16(slv_addr, 0x0121, resolution_reg);  /* RESOLUTION_REG */
  log->AddEvent(LogLevel_Info, F("Camera MEGA_CCM setup. Ret: "), String(ret));
}

/**
   @brief Load camera CFG from EEPROM
   @param none
   @return none
*/
void Camera::LoadCameraCfgFromEeprom() {
  log->AddEvent(LogLevel_Info, F("Load camera CFG from EEPROM"));
  PhotoQuality = config->LoadPhotoQuality();
  FrameSize = config->LoadFrameSize();
  TFrameSize = TransformFrameSizeDataType(config->LoadFrameSize());
  brightness = config->LoadBrightness();
  contrast = config->LoadContrast();
  saturation = config->LoadSaturation();
  awb = config->LoadAwb();
  awb_gain = config->LoadAwbGain();
  wb_mode = config->LoadAwbMode();
  aec2 = config->LoadAec2();
  ae_level = config->LoadAeLevel();
  aec_value = config->LoadAecValue();
  gain_ctrl = config->LoadGainCtrl();
  agc_gain = config->LoadAgcGain();
  bpc = config->LoadBpc();
  wpc = config->LoadWpc();
  raw_gama = config->LoadRawGama();
  hmirror = config->LoadHmirror();
  vflip = config->LoadVflip();
  lensc = config->LoadLensCorrect();
  exposure_ctrl = config->LoadExposureCtrl();
  CameraFlashEnable = config->LoadCameraFlashEnable();
  CameraFlashTime = config->LoadCameraFlashTime();
  imageExifRotation = config->LoadCameraImageExifRotation();
  StreamFrameSize = config->LoadStreamFrameSize();
  /* restore persisted zoom/pan/tilt (framesize is set above, so zoom clamps) */
  LoadPtzFromNvs();
}

/**
   @brief transform uint8_t from web interface to framesize_t
   @param uint8_t - int value from web
   @return framesize_t
*/
framesize_t Camera::TransformFrameSizeDataType(uint8_t i_data) {
  framesize_t ret = FRAMESIZE_QVGA;
  switch (i_data) {
    case 0:
      ret = FRAMESIZE_QVGA;
      break;
    case 1:
      ret = FRAMESIZE_CIF;
      break;
    case 2:
      ret = FRAMESIZE_VGA;
      break;
    case 3:
      ret = FRAMESIZE_SVGA;
      break;
    case 4:
      ret = FRAMESIZE_XGA;
      break;
    case 5:
      ret = FRAMESIZE_SXGA;
      break;
    case 6:
      ret = FRAMESIZE_UXGA;
      break;
    case 7:
      ret = FRAMESIZE_HD;
      break;
    case 8:
      ret = FRAMESIZE_FHD;
      break;
    case 9:
      ret = FRAMESIZE_QXGA;   /* 2048x1536 - OV3660, OV5640 */
      break;
    case 10:
      ret = FRAMESIZE_QSXGA;  /* 2560x1920 - OV5640 */
      break;
    default:
      ret = FRAMESIZE_QVGA;
      log->AddEvent(LogLevel_Warning, F("Bad frame size. Set default value. "), String(i_data));
      break;
  }

  return ret;
}

/**
   @brief Function set photo sending status
   @param bool i_data - true = on, false = off
   @return none
*/
void Camera::SetPhotoSending(bool i_data) {
  PhotoSending = i_data;
}

/**
   @brief Function set flash status
   @param bool i_data - true = on, false = off
   @return none
*/
void Camera::SetFlashStatus(bool i_data) {
#if (true == ENABLE_CAMERA_FLASH)
/* PWM control of the FLASH */
#if (true == CAMERA_FLASH_PWM_CTRL)
  if (true == i_data) {
    ledcWrite(FLASH_GPIO_NUM, FLASH_ON_STATUS);
  } else if (false == i_data) {
    ledcWrite(FLASH_GPIO_NUM, FLASH_OFF_STATUS);
  }

/* Digital control of the FLASH */
#elif (true == CAMERA_FLASH_DIGITAL_CTRL)
  if (true == i_data) {
    digitalWrite(FLASH_GPIO_NUM, HIGH);
  } else if (false == i_data) {
    digitalWrite(FLASH_GPIO_NUM, LOW);
  }
#endif

/* rgbLedWrite control of the FLASH */
#if (true == CAMERA_FLASH_NEOPIXEL)
  if (true == i_data) {
    rgbLedWrite(FLASH_NEOPIXEL_LED_PIN, RGB_BRIGHTNESS, RGB_BRIGHTNESS, RGB_BRIGHTNESS);
  } else if (false == i_data) {
    rgbLedWrite(FLASH_NEOPIXEL_LED_PIN, 0, 0, 0);
  }
#endif
#endif
}

/**
   @brief Function get flash status
   @param none
   @return bool - true = on, false = off
*/
bool Camera::GetFlashStatus() {
#if (true == ENABLE_CAMERA_FLASH)
#if (true == CAMERA_FLASH_PWM_CTRL)
  if (ledcRead(FLASH_GPIO_NUM) == FLASH_OFF_STATUS) {
    return false;
  } else if (ledcRead(FLASH_GPIO_NUM) == FLASH_ON_STATUS) {
    return true;
  }

#elif (true == CAMERA_FLASH_DIGITAL_CTRL)
  if (digitalRead(FLASH_GPIO_NUM) == LOW) {
    return false;
  } else if (digitalRead(FLASH_GPIO_NUM) == HIGH) {
    return true;
  }
#endif
#endif
  return false;
}

/**
   @brief Function set camer acfg
   @param none
   @return none
*/
void Camera::ApplyCameraCfg() {
  log->AddEvent(LogLevel_Info, F("Set camera CFG"));

  /* sensor configuration */
  sensor = esp_camera_sensor_get();

  /* NULL without the initialized camera driver, e.g. a setting from the web during ReinitCameraModule() in the photo task */
  if (NULL == sensor) {
    log->AddEvent(LogLevel_Error, F("Camera sensor is NULL. Skip camera CFG"));
    return;
  }

  /* MEGA_CCM: levels are 0-based with the neutral value in the middle (brightness 4, contrast 3, saturation 3), JPEG quality only 0 - high, 1 - default, 2 - low.
     Exposure and gain are automatic in the sensor, the manual settings of the driver (aec_value, agc_gain) are not used. Other settings are not supported by the sensor */
  if (true == MegaCcmSensor) {
    sensor->set_brightness(sensor, constrain(brightness / 32, -2, 2) + 4);
    sensor->set_contrast(sensor, constrain(contrast / 12, -2, 2) + 3);
    sensor->set_saturation(sensor, constrain(saturation / 32, -2, 2) + 3);
    sensor->set_special_effect(sensor, 0);
    sensor->set_wb_mode(sensor, wb_mode);
    sensor->set_hmirror(sensor, hmirror);
    sensor->set_vflip(sensor, vflip);
    sensor->set_quality(sensor, (PhotoQuality <= 20) ? 0 : ((PhotoQuality <= 40) ? 1 : 2));
    return;
  }

  /* Set the readout window / zoom FIRST. Changing the window (set_res_raw)
     resets ISP state (white balance etc.), so all the settings below are then
     applied on top of the final window - otherwise a zoom leaves a colour cast. */
  ApplyZoomWindow();

  /* Brightness/contrast/saturation: the driver only exposes -2..2 (very coarse).
     Call it first with a rough mapping so the SDE block stays enabled, then on
     OV5640/OV3660 overwrite the ISP magnitude registers directly for FINE
     control. Other sensors (OV2640) only get the coarse driver steps. The
     sliders now use a wide range (brightness/saturation -64..64, contrast
     -24..24) that maps onto the 0..255 ISP registers. Neutral = 0. */
  sensor->set_brightness(sensor, constrain(brightness / 32, -2, 2));
  /* /12 on coarse-only sensors, so the slider ends (+-24) reach the full +-2 */
  sensor->set_contrast(sensor, constrain(contrast / (HasOv5640StyleRegisters() ? 16 : 12), -2, 2));
  sensor->set_saturation(sensor, constrain(saturation / 32, -2, 2));
  if ((true == HasOv5640StyleRegisters()) && (sensor->set_reg != NULL)) {
    int bmag = (brightness < 0) ? -brightness : brightness;
    if (bmag > 255) bmag = 255;
    sensor->set_reg(sensor, 0x5587, 0xFF, bmag);                            // Y brightness magnitude
    sensor->set_reg(sensor, 0x5588, 0xFF, (brightness < 0) ? 0x09 : 0x01);  // Y brightness sign
    int cv = 0x20 + contrast;  if (cv < 0) cv = 0;  if (cv > 255) cv = 255;
    sensor->set_reg(sensor, 0x5586, 0xFF, cv);                             // contrast gain (0x20 = neutral)
    sensor->set_reg(sensor, 0x5585, 0xFF, 0x00);                          // contrast Y offset
    int sv = 0x40 + saturation;  if (sv < 0) sv = 0;  if (sv > 255) sv = 255;
    sensor->set_reg(sensor, 0x5583, 0xFF, sv);                            // saturation U (0x40 = neutral)
    sensor->set_reg(sensor, 0x5584, 0xFF, sv);                            // saturation V
  }
  sensor->set_special_effect(sensor, 0);              // 0 to 6 (0 - No Effect, 1 - Negative, 2 - Grayscale, 3 - Red Tint, 4 - Green Tint, 5 - Blue Tint, 6 - Sepia)
  sensor->set_whitebal(sensor, awb);                  // automatic white balancing 0 = disable , 1 = enable
  sensor->set_awb_gain(sensor, awb_gain);             // automatic white balancing gain 0 = disable , 1 = enable
  sensor->set_wb_mode(sensor, wb_mode);               // white balancing mode 0 to 4 - if awb_gain enabled (0 - Auto, 1 - Sunny, 2 - Cloudy, 3 - Office, 4 - Home)
  sensor->set_exposure_ctrl(sensor, exposure_ctrl);   // exposition controll 0 = disable , 1 = enable
  sensor->set_aec2(sensor, aec2);                     // enable exposition controll 0 = disable , 1 = enable
  sensor->set_ae_level(sensor, ae_level);             // automatic exposition level -2 to 2
  sensor->set_aec_value(sensor, aec_value);           // expozition time - 0 to 1200
  sensor->set_gain_ctrl(sensor, gain_ctrl);           // automatic gain controll 0 = disable , 1 = enable
  sensor->set_agc_gain(sensor, agc_gain);             // automatic gain controll level 0 to 30
  sensor->set_gainceiling(sensor, (gainceiling_t)0);  // maximum gain 0 to 6
  sensor->set_bpc(sensor, bpc);                       // bad pixel correction 0 = disable , 1 = enable
  sensor->set_wpc(sensor, wpc);                       // white pixel correction 0 = disable , 1 = enable
  sensor->set_raw_gma(sensor, raw_gama);              // raw gama correction 0 = disable , 1 = enable
  sensor->set_lenc(sensor, lensc);                    // lens correction 0 = disable , 1 = enable
  /* "Image rotation 180 deg" is done in the sensor (mirror + flip both toggled)
     rather than with an EXIF tag, so the live stream and the AVI timelapse -
     whose players ignore EXIF - are the right way up too. The user's own
     mirror/flip switches still apply on top (XOR). */
  const bool rot180 = SensorRotates180();
  sensor->set_hmirror(sensor, hmirror ^ rot180);      // horizontal mirror 0 = disable , 1 = enable
  sensor->set_vflip(sensor, vflip ^ rot180);          // vertical flip 0 = disable , 1 = enable
  sensor->set_dcw(sensor, 1);                         // 0 = disable , 1 = enable
  sensor->set_colorbar(sensor, 0);                    // external collor lines, 0 = disable , 1 = enable
}

/**
   @brief Set digital zoom (100 = 1.0x, 200 = 2.0x, ...).

          Software zoom: the sensor keeps outputting the full framesize (so the
          colour/white balance is always the sensor's normal, correct full-frame
          path), and the centre of each captured JPEG is cropped in the pixel
          domain by ApplySoftwareZoom(). This avoids the OV5640 ISP-windowing
          (set_res_raw) colour cast completely - the trade-off is that a zoomed
          image is a lower-resolution centre crop (1:1 pixels, no upscaling).
   @param uint16_t - zoom percent (100..400)
   @return none
*/
void Camera::SetZoom(uint16_t i_percent) {
  uint16_t maxz = GetMaxZoom();
  if (i_percent < 100) i_percent = 100;
  if (i_percent > maxz) i_percent = maxz;
  zoom = i_percent;
  /* nothing to reconfigure on the sensor - the crop happens per captured frame */
  SavePtzToNvs();  /* zoom changes are infrequent (slider release); persist */
}

/**
   @brief Load the persisted zoom/pan/tilt from NVS (silently keeps defaults if
          none saved). Zoom is clamped to the current framesize maximum.
*/
void Camera::LoadPtzFromNvs() {
  Preferences p;
  if (!p.begin(CAM_PTZ_NS, true)) {
    return;
  }
  uint16_t z = p.getUShort("zoom", zoom);
  uint8_t pn = p.getUChar("pan", panPos);
  uint8_t tl = p.getUChar("tilt", tiltPos);
  bool old_live = p.isKey("live");
  if (true == old_live) {
    StreamFrameSize = p.getUChar("live", StreamFrameSize);
  }
  p.end();

  /* variants up to .51 had the resolution of the stream here, now it is in EEPROM: move it once */
  if ((true == old_live) && (true == p.begin(CAM_PTZ_NS, false))) {
    config->SaveStreamFrameSize(StreamFrameSize);
    p.remove("live");
    p.end();
  }

  panPos  = (pn > 100) ? 100 : pn;
  tiltPos = (tl > 100) ? 100 : tl;
  if (z < 100) z = 100;
  uint16_t mx = GetMaxZoom();
  if (z > mx) z = mx;
  zoom = z;
}

/**
   @brief Persist the current zoom/pan/tilt to NVS. Preferences skips the write
          when the value is unchanged, so repeated calls do not wear the flash.
*/
void Camera::SavePtzToNvs() {
  Preferences p;
  if (!p.begin(CAM_PTZ_NS, false)) {
    return;
  }
  p.putUShort("zoom", zoom);
  p.putUChar("pan", panPos);
  p.putUChar("tilt", tiltPos);
  p.end();
}

uint16_t Camera::GetZoom() {
  return zoom;
}

/**
   @brief Maximum digital zoom allowed for the current framesize.

          Zoom is a centre crop of the captured frame, so at zoom Z the output
          is (framesize / Z). We cap Z so the crop never falls below
          ZOOM_MIN_OUTPUT_WIDTH x ZOOM_MIN_OUTPUT_HEIGHT (whichever dimension is
          the tighter limit wins), and never above ZOOM_MAX_PERCENT. Small
          framesizes therefore allow little or no zoom; large ones allow more.
   @return uint16_t - maximum zoom percent (>= 100)
*/
uint16_t Camera::GetMaxZoom() {
  uint16_t w = GetFrameSizeWidth();
  uint16_t h = GetFrameSizeHeight();
  if (w == 0 || h == 0) return 100;

  uint32_t zw = (uint32_t)w * 100 / ZOOM_MIN_OUTPUT_WIDTH;
  uint32_t zh = (uint32_t)h * 100 / ZOOM_MIN_OUTPUT_HEIGHT;
  uint32_t z = (zw < zh) ? zw : zh;

  if (z < 100) z = 100;
  if (z > ZOOM_MAX_PERCENT) z = ZOOM_MAX_PERCENT;
  return (uint16_t)z;
}

/**
   @brief Set pan/tilt position of the zoom crop window (0..100, 50 = centred).
          Takes effect on the next captured frame (no sensor reconfig needed).
*/
void Camera::SetPan(uint8_t i_pos) {
  panPos = (i_pos > 100) ? 100 : i_pos;
}

void Camera::SetTilt(uint8_t i_pos) {
  tiltPos = (i_pos > 100) ? 100 : i_pos;
}

/**
   @brief Persist the current pan/tilt (and zoom) to NVS. Called on drag-release
          so a live drag doesn't write flash on every step.
*/
void Camera::SavePanTilt() {
  SavePtzToNvs();
}

uint8_t Camera::GetPan() {
  return panPos;
}

uint8_t Camera::GetTilt() {
  return tiltPos;
}

/**
   @brief Keep the sensor at the full configured framesize. Digital zoom is now
          done in software (ApplySoftwareZoom), so the sensor window is never
          changed - this just guarantees the full frame after any reconfig.
*/
void Camera::ApplyZoomWindow() {
  if (sensor == NULL) {
    return;
  }
  sensor->set_framesize(sensor, GetSensorFrameSize());
}

/**
   @brief Apply the digital zoom to the freshly captured JPEG in FrameBuffer.

          Decodes the JPEG to RGB565, copies out a centered crop of
          (100/zoom) of the frame, re-encodes that crop to JPEG and writes it
          back into FrameBuffer (in place, never exceeding the original length,
          so the driver-owned buffer is never overrun). Colour is untouched
          because the sensor produced a normal full-frame image.

          For big framesizes the decode is done at a reduced JPEG scale so the
          intermediate RGB buffer fits in PSRAM; the zoomed output is then a
          smaller image showing the zoomed field of view.
*/
void Camera::ApplySoftwareZoom() {
  if (zoom <= 100 || FrameBuffer == NULL || FrameBuffer->len < 100) {
    return;
  }

  const int w = FrameBuffer->width;
  const int h = FrameBuffer->height;
  const size_t origLen = FrameBuffer->len;
  if (w <= 0 || h <= 0) return;

  /* pick a decode scale so the decoded RGB565 frame fits comfortably in PSRAM */
  size_t freeps = ESP.getFreePsram();
  int shift = 0;
  while (((size_t)(w >> shift) * (h >> shift) * 2) > (freeps / 3) && shift < 3) {
    shift++;
  }
  esp_jpeg_image_scale_t sc = (shift == 0) ? JPG_SCALE_NONE : (shift == 1) ? JPG_SCALE_2X
                                                          : (shift == 2) ? JPG_SCALE_4X
                                                                         : JPG_SCALE_8X;
  const int decW = w >> shift;
  const int decH = h >> shift;
  if (decW < 16 || decH < 16) return;

  uint8_t *src = (uint8_t *)heap_caps_malloc((size_t)decW * decH * 2, MALLOC_CAP_SPIRAM);
  if (src == NULL) {
    log->AddEvent(LogLevel_Warning, F("Zoom: no PSRAM for decode buffer"));
    return;
  }

  if (!jpg2rgb565(FrameBuffer->buf, origLen, src, sc)) {
    log->AddEvent(LogLevel_Warning, F("Zoom: JPEG decode failed"));
    free(src);
    return;
  }

  /* crop size = decoded size * 100 / zoom */
  int cropW = (int)((long)decW * 100L / zoom);
  int cropH = (int)((long)decH * 100L / zoom);
  cropW &= ~1;  cropH &= ~1;              /* keep even for the JPEG encoder */
  if (cropW < 16) cropW = 16;
  if (cropH < 16) cropH = 16;

  /* pan/tilt: position the crop window within the frame. panPos/tiltPos are
     0..100 in DISPLAY space (what the user drags). The viewer applies the EXIF
     rotation AFTER this crop, so map the display position back through the
     rotation to sensor space, otherwise a rotated image pans the wrong way.
     (imageExifRotation: 1 = 0deg, 3 = 180deg, 6 = 90deg CW, 8 = 270deg CW.)
     Horizontal mirror / vertical flip need no compensation - they are baked
     into the frame the crop already operates on. At zoom 1.0x there is no
     travel so it stays centred regardless. */
  int sx, sy;
  switch (GetExifOrientationTag()) {  /* 180 deg done in the sensor -> 1 */
    case 3:  sx = 100 - panPos;  sy = 100 - tiltPos;  break;  /* 180 deg */
    case 6:  sx = tiltPos;       sy = 100 - panPos;   break;  /* 90 deg CW */
    case 8:  sx = 100 - tiltPos; sy = panPos;         break;  /* 270 deg CW */
    default: sx = panPos;        sy = tiltPos;        break;  /* 0 deg */
  }
  const int rangeX = decW - cropW;
  const int rangeY = decH - cropH;
  int cropX = (rangeX > 0) ? (rangeX * sx / 100) : 0;
  int cropY = (rangeY > 0) ? (rangeY * sy / 100) : 0;
  cropX &= ~1;  cropY &= ~1;              /* keep even (chroma alignment) */
  if (cropX < 0) cropX = 0;  if (cropX > rangeX) cropX = rangeX;
  if (cropY < 0) cropY = 0;  if (cropY > rangeY) cropY = rangeY;

  /* Crop the centre and expand RGB565 -> RGB888 in one pass.

     We encode RGB888 (not RGB565) to avoid the library's ambiguous RGB565
     handling: the RGB565 re-encode path both scrambled the byte order and
     under-scaled the 5/6-bit channels (correct hue but far too dark). Here we
     read the decoded RGB565 as native little-endian and expand each channel to
     full 8-bit with bit replication (so 0x1F -> 0xFF, i.e. white stays white). */
  uint8_t *dst = (uint8_t *)heap_caps_malloc((size_t)cropW * cropH * 3, MALLOC_CAP_SPIRAM);
  if (dst == NULL) {
    log->AddEvent(LogLevel_Warning, F("Zoom: no PSRAM for crop buffer"));
    free(src);
    return;
  }

  for (int y = 0; y < cropH; y++) {
    const uint8_t *srow = src + (((size_t)(cropY + y) * decW) + cropX) * 2;
    uint8_t *drow = dst + (size_t)y * cropW * 3;
    for (int x = 0; x < cropW; x++) {
      uint16_t p = (uint16_t)srow[0] | ((uint16_t)srow[1] << 8);  /* little-endian */
      srow += 2;
      uint8_t r5 = (p >> 11) & 0x1F;
      uint8_t g6 = (p >> 5) & 0x3F;
      uint8_t b5 = p & 0x1F;
      /* esp32-camera stores RGB888 as B,G,R in memory - fmt2jpg reads it that
         way, so write B,G,R (channels expanded to full 8-bit with replication) */
      *drow++ = (uint8_t)((b5 << 3) | (b5 >> 2));   /* B: 5 -> 8 bit */
      *drow++ = (uint8_t)((g6 << 2) | (g6 >> 4));   /* G: 6 -> 8 bit */
      *drow++ = (uint8_t)((r5 << 3) | (r5 >> 2));   /* R: 5 -> 8 bit */
    }
  }
  free(src);

  /* re-encode; drop quality until it fits inside the original buffer length */
  uint8_t *jout = NULL;
  size_t jlen = 0;
  uint8_t q = 90;
  bool ok = false;
  for (int t = 0; t < 4; t++) {
    if (!fmt2jpg(dst, (size_t)cropW * cropH * 3, cropW, cropH, PIXFORMAT_RGB888, q, &jout, &jlen)) {
      jout = NULL;
      break;
    }
    if (jlen <= origLen) {
      ok = true;
      break;
    }
    free(jout);
    jout = NULL;
    if (q <= 35) break;
    q -= 15;
  }

  free(dst);

  if (ok && jout != NULL) {
    memcpy(FrameBuffer->buf, jout, jlen);
    FrameBuffer->len = jlen;
    FrameBuffer->width = cropW;
    FrameBuffer->height = cropH;
    log->AddEventRoutine(LogLevel_Info, "Zoom " + String(zoom) + "% -> " + String(cropW) + "x" + String(cropH));
  } else {
    log->AddEvent(LogLevel_Warning, F("Zoom: re-encode did not fit, sent full frame"));
  }
  if (jout != NULL) free(jout);
}

/**
   @brief Lock exposure (and gain) at the current auto-metered level to stop the
          OV5640's auto-exposure "hunting" (image swinging bright/dark) on a
          fixed scene.

          Reads the live exposure the sensor's AEC has settled on (OV5640/OV3660
          registers 0x3500..0x3502 = 20-bit, >>4 gives the exposure lines that
          set_aec_value uses; the OV2640 has its own registers), pins it, and turns OFF auto-exposure and auto-gain
          so nothing keeps re-metering. White balance is left on auto (it wasn't
          the cause and freezing it across a reboot would need extra state).
          Undo it any time with the "Automatic Exposure Control" / "Automatic
          gain control" switches, which re-enable the auto loops.
   @return bool - true if the lock was applied
*/
bool Camera::LockExposureToCurrent() {
  sensor = esp_camera_sensor_get();
  if (sensor == NULL || sensor->get_reg == NULL) {
    log->AddEvent(LogLevel_Warning, F("Exposure lock not supported by this sensor"));
    return false;
  }

  int expValue = 0;
  int agcValue = agc_gain;                     /* keep current if the read fails */

  if (OV2640_PID == sensor->id.PID) {
    /* OV2640 sensor bank (0x1xx in the driver's get_reg): 16-bit exposure in
       REG45[5:0] : AEC[7:0] : REG04[1:0], gain in register 0x00 */
    int hi = sensor->get_reg(sensor, 0x145, 0x3F);
    int mid = sensor->get_reg(sensor, 0x110, 0xFF);
    int lo = sensor->get_reg(sensor, 0x104, 0x03);
    if (hi < 0 || mid < 0 || lo < 0) {
      log->AddEvent(LogLevel_Warning, F("Exposure lock: exposure register read failed"));
      return false;
    }
    expValue = (hi << 10) | (mid << 2) | lo;

    /* gain = 2^(number of set bits 7..4) * (1 + bits[3:0] / 16). The driver's
       set_agc_gain index is the real gain minus one (0 = 1x, 1 = 2x, ...) */
    int g = sensor->get_reg(sensor, 0x100, 0xFF);
    if (g >= 0) {
      int gain16 = 16 + (g & 0x0F);
      for (int b = 4; b < 8; b++) {
        if (g & (1 << b)) gain16 *= 2;
      }
      agcValue = (gain16 + 8) / 16 - 1;
    }

  } else if (true == HasOv5640StyleRegisters()) {
    /* read the exposure the auto loop has currently settled on */
    int r0 = sensor->get_reg(sensor, 0x3500, 0xFF);
    int r1 = sensor->get_reg(sensor, 0x3501, 0xFF);
    int r2 = sensor->get_reg(sensor, 0x3502, 0xFF);
    if (r0 < 0 || r1 < 0 || r2 < 0) {
      log->AddEvent(LogLevel_Warning, F("Exposure lock: exposure register read failed"));
      return false;
    }
    uint32_t rawExp = ((uint32_t)r0 << 16) | ((uint32_t)r1 << 8) | (uint32_t)r2;
    expValue = (int)(rawExp >> 4);              /* -> set_aec_value domain */

    /* read the gain it settled on (0x350A[1:0]:0x350B = 10-bit, real gain = reg/16) */
    int g0 = sensor->get_reg(sensor, 0x350A, 0xFF);
    int g1 = sensor->get_reg(sensor, 0x350B, 0xFF);
    if (g0 >= 0 && g1 >= 0) {
      int gainReg = (((g0 & 0x03) << 8) | (g1 & 0xFF));
      agcValue = (gainReg / 16);                 /* approx real-gain multiplier */
    }
  } else {
    log->AddEvent(LogLevel_Warning, F("Exposure lock not supported by this sensor"));
    return false;
  }

  /* clamp to the config/UI range */
  expValue = constrain(expValue, 1, 1200);
  agcValue = constrain(agcValue, 0, 30);

  /* persist the pinned values and turn the auto loops OFF */
  aec_value = expValue;      config->SaveAecValue(expValue);
  exposure_ctrl = false;     config->SaveExposureCtrl(false);
  agc_gain = agcValue;       config->SaveAgcGain(agcValue);
  gain_ctrl = false;         config->SaveGainCtrl(false);

  /* re-apply: ApplyCameraCfg sets manual exposure/gain to the saved values */
  ApplyCameraCfg();
  log->AddEvent(LogLevel_Info, "Exposure locked (aec=" + String(expValue) + ", agc=" + String(agcValue) + ")");
  return true;
}

/**
   @brief Save the current image-tuning settings as a preset in NVS flash, so a
          good setup (e.g. after locking exposure and nudging brightness/
          contrast/saturation) can be restored later with LoadSettingsPreset().
   @return bool - true on success
*/
bool Camera::SaveSettingsPreset() {
  Preferences p;
  if (!p.begin(CAM_PRESET_NS, false)) {
    log->AddEvent(LogLevel_Error, F("Camera preset: NVS open failed"));
    return false;
  }
  p.putChar("bri", brightness);
  p.putChar("con", contrast);
  p.putChar("sat", saturation);
  p.putBool("hm", hmirror);
  p.putBool("vf", vflip);
  p.putBool("exp", exposure_ctrl);
  p.putBool("awb", awb);
  p.putBool("awbg", awb_gain);
  p.putUChar("wbm", wb_mode);
  p.putBool("bpc", bpc);
  p.putBool("wpc", wpc);
  p.putBool("gma", raw_gama);
  p.putBool("aec2", aec2);
  p.putChar("ael", ae_level);
  p.putUShort("aecv", aec_value);
  p.putBool("gc", gain_ctrl);
  p.putUChar("agc", agc_gain);
  p.putUShort("zoom", zoom);
  p.putUChar("pan", panPos);
  p.putUChar("tilt", tiltPos);
  p.putBool("saved", true);
  p.end();
  log->AddEvent(LogLevel_Info, F("Camera settings preset saved"));
  return true;
}

/**
   @brief Restore the last saved image-tuning preset (see SaveSettingsPreset).
          The values are applied and also written to the normal EEPROM config so
          they persist across a reboot.
   @return bool - true if a preset existed and was applied
*/
bool Camera::LoadSettingsPreset() {
  Preferences p;
  if (!p.begin(CAM_PRESET_NS, true)) {
    log->AddEvent(LogLevel_Warning, F("Camera preset: none saved yet"));
    return false;
  }
  if (!p.getBool("saved", false)) {
    p.end();
    log->AddEvent(LogLevel_Warning, F("Camera preset: none saved yet"));
    return false;
  }

  brightness    = p.getChar("bri", brightness);
  contrast      = p.getChar("con", contrast);
  saturation    = p.getChar("sat", saturation);
  hmirror       = p.getBool("hm", hmirror);
  vflip         = p.getBool("vf", vflip);
  exposure_ctrl = p.getBool("exp", exposure_ctrl);
  awb           = p.getBool("awb", awb);
  awb_gain      = p.getBool("awbg", awb_gain);
  wb_mode       = p.getUChar("wbm", wb_mode);
  bpc           = p.getBool("bpc", bpc);
  wpc           = p.getBool("wpc", wpc);
  raw_gama      = p.getBool("gma", raw_gama);
  aec2          = p.getBool("aec2", aec2);
  ae_level      = p.getChar("ael", ae_level);
  aec_value     = p.getUShort("aecv", aec_value);
  gain_ctrl     = p.getBool("gc", gain_ctrl);
  agc_gain      = p.getUChar("agc", agc_gain);
  uint16_t pZoom = p.getUShort("zoom", zoom);   /* older presets default to current */
  uint8_t  pPan  = p.getUChar("pan", panPos);
  uint8_t  pTilt = p.getUChar("tilt", tiltPos);
  p.end();

  /* persist into the normal config so the loaded preset survives a reboot */
  config->SaveBrightness(brightness);
  config->SaveContrast(contrast);
  config->SaveSaturation(saturation);
  config->SaveHmirror(hmirror);
  config->SaveVflip(vflip);
  config->SaveExposureCtrl(exposure_ctrl);
  config->SaveAwb(awb);
  config->SaveAwbGain(awb_gain);
  config->SaveAwbMode(wb_mode);
  config->SaveBpc(bpc);
  config->SaveWpc(wpc);
  config->SaveRawGama(raw_gama);
  config->SaveAec2(aec2);
  config->SaveAeLevel(ae_level);
  config->SaveAecValue(aec_value);
  config->SaveGainCtrl(gain_ctrl);
  config->SaveAgcGain(agc_gain);

  /* restore zoom/pan/tilt: set pan/tilt first, then SetZoom clamps to the
     current framesize and persists all three to NVS */
  SetPan(pPan);
  SetTilt(pTilt);
  SetZoom(pZoom);

  ApplyCameraCfg();
  log->AddEvent(LogLevel_Info, F("Camera settings preset loaded"));
  return true;
}

/**
   @brief Whether a saved camera-settings preset exists.
   @return bool
*/
bool Camera::HasSettingsPreset() {
  Preferences p;
  if (!p.begin(CAM_PRESET_NS, true)) {
    return false;
  }
  bool has = p.getBool("saved", false);
  p.end();
  return has;
}

/**
   @brief Function for reinit camera module. Under frameBufferSemaphore: deinit frees the queues and frame buffers of the driver,
          esp_camera_fb_get() in another task (photo, stream, web) would use them (assert in xQueueReceive).
          The caller must not hold frameBufferSemaphore, it is not recursive.
   @param none
   @return none
*/
void Camera::ReinitCameraModule() {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  if (true == LiveVideo) {
    /* the live video runs in YUV with its own frame size: only the settings, the reinit with the new frame size and quality follows after the session */
    log->AddEvent(LogLevel_Info, F("Camera reinit during the live video: settings only, the rest after the session"));
    ApplyCameraCfg();
    xSemaphoreGive(frameBufferSemaphore);
    return;
  }
  ReinitLocked();
  xSemaphoreGive(frameBufferSemaphore);
}

/**
   @brief Reinit of the camera module in the photo mode (JPEG). Call with frameBufferSemaphore taken
   @param none
   @return none
*/
void Camera::ReinitLocked() {
  esp_err_t err = esp_camera_deinit();
  if (err != ESP_OK) {
    log->AddEvent(LogLevel_Warning, F("Camera error deinit camera module. Error: "), String(err, HEX));
  }
  /* deinit released the frame buffers of the driver */
  FrameBufferHeld = false;
  delay(100);
  InitCameraModule();
  ApplyCameraCfg();
  /* the init sets the frame size of the photo, the stream can run in the meantime */
  if ((GetSensorFrameSize() != TFrameSize) && (NULL != sensor)) {
    sensor->set_framesize(sensor, GetSensorFrameSize());
  }
  StreamSkipFrames = 2;
  /* Re-init resets the sensor, so the AF firmware must be uploaded again */
  InitAutofocus();
}

/**
   @brief Reinit the camera module after the change of the frame size or the photo quality (web, serial console). Called by the photo task
          before sending the photo. The photo task sends the photo to Prusa Connect and saves it to the SD card from the frame buffer
          of the driver without frameBufferSemaphore, the reinit from the web (async_tcp) released the frame buffer during it (crash in SavePhotoToSdCard()).
   @param none
   @return none
*/
void Camera::ProcessReinitRequest() {
  if (true == ReinitRequest) {
    ReinitRequest = false;
    log->AddEvent(LogLevel_Info, F("Reinit camera module, new frame size or photo quality"));
    ReinitCameraModule();
  }
}

/**
   @brief Request the photo from the web (Refresh Snapshot), the photo task captures it (ProcessCaptureRequest()).
          The capture in the web server (async_tcp) during sending the photo of the photo task cleared CameraCaptureSuccess (the photo was not sent),
          and the reinit after the failed captures released the frame buffer used by the photo task
   @param none
   @return none
*/
void Camera::SetCaptureRequest() {
  CaptureRequest = true;
}

/**
   @brief Capture the photo requested from the web. Called by the photo task, not during sending and saving the photo
   @param none
   @return none
*/
void Camera::ProcessCaptureRequest() {
  if (true == CaptureRequest) {
    CaptureRequest = false;
    log->AddEvent(LogLevel_Verbose, F("Capture photo requested from the web"));
    CapturePhoto();
  }
}

/**
   @brief Function for get camera model and type
   @param void
   @return none
*/
void Camera::GetCameraModel() {
  log->AddEvent(LogLevel_Info, F("Get camera model and type"));
  if (sensor == NULL) {
    log->AddEvent(LogLevel_Error, F("Camera sensor is NULL"));
    return;
  } 
  
  camera_sensor_info_t *info = esp_camera_sensor_get_info(&sensor->id);
  if (info == NULL) {
    log->AddEvent(LogLevel_Error, F("Camera sensor info is NULL"));
    return;
  }

  CameraType = (camera_pid_t) sensor->id.PID;
  CameraName = info->name;

  /* EXIF make and model from the detected sensor. Make is known only for OmniVision (OV) and GalaxyCore (GC) sensors */
  const char *make = "";
  if (0 == strncmp(info->name, "OV", 2)) {
    make = "OmniVision";
  } else if (0 == strncmp(info->name, "GC", 2)) {
    make = "GalaxyCore";
  }
  update_exif_camera(make, info->name);

  log->AddEvent(LogLevel_Info, F("Camera type: "), String(CameraType));
  log->AddEvent(LogLevel_Info, F("Camera name: "), String(CameraName));
  log->AddEvent(LogLevel_Info, F("Camera model: "), String(info->model));
  log->AddEvent(LogLevel_Info, F("Camera PID: "), String(info->pid));
  log->AddEvent(LogLevel_Info, F("Camera MAX framesize: "), String(info->max_size));
  log->AddEvent(LogLevel_Info, F("Camera supported framesizes: "), String(FrameSizeSupported, BIN));
  log->AddEvent(LogLevel_Info, F("Camera support jpeg: "), String(info->support_jpeg));
}

/**
   @brief Capture Photo and Save it to string array
   @param none
   @return none
*/
void Camera::CapturePhoto() {

  /* Check if photo is already sending */
  if (true == PhotoSending) {
    log->AddEventRoutine(LogLevel_Info, F("Sending photo"));
    return;
  }

  if (!xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY)) {
    log->AddEvent(LogLevel_Error, F("Failed to take frame buffer semaphore"));
    return;
  }

  /* the live video starts in a moment: no photo now (about 1-3 s at full resolution), the next photo comes from the live video */
  if ((true == IsLiveVideoPending()) && (false == LiveVideo)) {
    CameraCaptureSuccess = false;
    xSemaphoreGive(frameBufferSemaphore);
    log->AddEvent(LogLevel_Info, F("Photo skipped: the live video starts"));
    return;
  }

  /* live video (WebRTC): the photo is the JPEG of the YUV frame of the video, in the frame size of the video */
  if (true == LiveVideo) {
    CameraCaptureSuccess = false;
    if (true == CameraFlashEnable) {
      SetFlashStatus(true);
      delay(CameraFlashTime);
    }
    uint8_t *jpg = NULL;
    size_t jpg_len = 0;
    uint16_t w = 0, h = 0;
    const bool ok = LiveCaptureJpeg(&jpg, &jpg_len, &w, &h);
    if (true == CameraFlashEnable) {
      SetFlashStatus(false);
    }
    if (true == ok) {
      camera_fb_t jfb = {};
      jfb.buf = jpg;
      jfb.len = jpg_len;
      jfb.width = w;
      jfb.height = h;
      jfb.format = PIXFORMAT_JPEG;
      FrameBuffer = &jfb;
      FrameBufferHeld = true;
      PhotoExifData.header = NULL;
      update_exif_from_cfg(GetExifOrientationTag());
      get_exif_header(FrameBuffer, &PhotoExifData.header, &PhotoExifData.len);
      PhotoExifData.offset = get_jpeg_data_offset(FrameBuffer);
      if (true == KeepPhoto()) {
        PhotoId = (0 == PhotoId) ? (esp_random() >> 8) + 1 : PhotoId + 1;
        PhotoMillis = millis();
        PhotoFromLiveVideo = true;
        CameraCaptureSuccess = true;
      }
      /* not a frame buffer of the driver */
      FrameBuffer = NULL;
      FrameBufferHeld = false;
      log->AddEventRoutine(LogLevel_Info, "Photo from the live video: " + String(jpg_len) + " B, " + String(w) + " x " + String(h));
    } else {
      log->AddEvent(LogLevel_Error, F("Camera capture failed! photo from the live video"));
    }
    free(jpg);
    xSemaphoreGive(frameBufferSemaphore);
    return;
  }

  /* the stream waits for the semaphore. With another resolution of the stream, the sensor is set to the resolution of the photo for a moment */
  const bool streaming = (StreamClients > 0);
  bool captured = false;
  ReturnFrameBufferToDriver();
  if ((true == SetSensorStreamSize(false)) || (true == PhotoSettle)) {
    PhotoSettle = false;
    /* frames with the old size, and then the exposure settles */
    const uint32_t start = millis();
    for (int i = 0; (i < 12) && (false == IsLiveVideoPending()) && ((i < 3) || ((millis() - start) < STREAM_PHOTO_SETTLE_TIME)); i++) {
      camera_fb_t *frame = esp_camera_fb_get();
      if (NULL == frame) {
        break;
      }
      esp_camera_fb_return(frame);
    }
  }

  CameraCaptureSuccess = false;
  /* check flash, and enable FLASH LED */
  if (true == CameraFlashEnable) {
    SetFlashStatus(true);
    delay(CameraFlashTime);
  }

  /* return the photo from the previous cycle, only when it is still held */
  ReturnFrameBufferToDriver();

  /* Capturing a training photo. Without this sequence, the camera will not obtain the current photo but photo from the previous cycle.
     Not when the live video waits: then the photo can be one frame older */
  const bool live_pending = IsLiveVideoPending();
  FrameBuffer = (true == live_pending) ? NULL : esp_camera_fb_get();
  FrameBufferHeld = (NULL != FrameBuffer);
  if (FrameBuffer) {
    ReturnFrameBufferToDriver();
    log->AddEvent(LogLevel_Verbose, F("Camera capture training photo"));
  } else if (false == live_pending) {
    esp_camera_fb_return(FrameBuffer);
    log->AddEvent(LogLevel_Error, F("Camera capture failed training photo"));
    //ReinitCameraModule();
  }

  int attempts = 0;
  const int maxAttempts = 5;
  PhotoExifData.header = NULL;
  do {
    /* return invalid frame buffer from the previous attempt to the camera driver. Camera has only one frame buffer */
    if ((attempts > 0) && (FrameBuffer != NULL)) {
      ReturnFrameBufferToDriver();
      FrameBuffer = NULL;
    }

    log->AddEventRoutine(LogLevel_Info, F("Taking photo..."));

    FrameBuffer = esp_camera_fb_get();
    FrameBufferHeld = (NULL != FrameBuffer);
    if (!FrameBuffer) {
      CameraCaptureFailedCounter++;
      log->AddEvent(LogLevel_Error, F("Camera capture failed! photo. Attempt: "), String(CameraCaptureFailedCounter));
      /* without return: below is disabled flash, released semaphore and checked counter for reinit camera module */
      break;
    }

    char buf[150] = { '\0' };
    uint8_t ControlFlag = (uint8_t)FrameBuffer->buf[15];
    sprintf(buf, "The picture has been saved. Size: %d bytes, Photo resolution: %zu x %zu", FrameBuffer->len, FrameBuffer->width, FrameBuffer->height);
    log->AddEventRoutine(LogLevel_Info, buf);

    if (ControlFlag != 0x00) {
      log->AddEvent(LogLevel_Error, "Camera capture failed! flag: " + String(ControlFlag, HEX));
      FrameBuffer->len = 0;

    } else {
      log->AddEventRoutine(LogLevel_Info, F("Photo OK! "), String(ControlFlag, HEX));
      CameraCaptureFailedCounter = 0;

      /* apply digital zoom (centre crop) before the EXIF header is built,
         so the header matches the final (possibly cropped) dimensions */
      ApplySoftwareZoom();

      /* generate exif header */
      update_exif_from_cfg(GetExifOrientationTag());
      get_exif_header(FrameBuffer, &PhotoExifData.header, &PhotoExifData.len);
      PhotoExifData.offset = get_jpeg_data_offset(FrameBuffer);
      captured = true;
      
      if (PhotoExifData.header != NULL) {
        log->AddEventRoutine(LogLevel_Info, F("Exif header OK! Len: "), String(PhotoExifData.len));
      } else {
        log->AddEvent(LogLevel_Error, F("Exif header failed! "), String(PhotoExifData.len));
      }
    }

    attempts++;
    if (attempts >= maxAttempts) {
      log->AddEvent(LogLevel_Error, F("Failed to capture a valid photo after max attempts"));
      break;
    }
  } while (!(FrameBuffer->len > 100));

  /* Disable flash */
  if (true == CameraFlashEnable) {
    SetFlashStatus(false);
  }

  /* sending and saving uses the copy, the stream can overwrite the frame buffer */
  if ((true == captured) && (true == KeepPhoto())) {
    /* random start, so that an open web page also notices the first photo after a restart */
    PhotoId = (0 == PhotoId) ? (esp_random() >> 8) + 1 : PhotoId + 1;
    PhotoMillis = millis();
    PhotoFromLiveVideo = false;
    CameraCaptureSuccess = true;
  }

  if (true == streaming) {
    ReturnFrameBufferToDriver();
    if (true == SetSensorStreamSize(true)) {
      StreamSkipFrames = 2;
    }
  }
  xSemaphoreGive(frameBufferSemaphore);

  /* Reinit camera module if photo capture failed */
  if (CameraCaptureFailedCounter > CAMERA_MAX_FAIL_CAPTURE) { 
    log->AddEvent(LogLevel_Error, F("Camera capture failed! photo max attempts"));
    CameraCaptureFailedCounter = 0;
    ReinitCameraModule();
  }
}

/**
   @brief Capture one frame of the stream and copy it to the buffer of the stream. The frame buffer is returned to the camera driver
          right away: the stream does not read it during sending, so the camera can be initialized again (new resolution) while the stream runs
   @param uint8_t ** - buffer of the stream in PSRAM, allocated or enlarged here. The caller releases it with heap_caps_free()
   @param size_t * - size of the buffer
   @param size_t * - length of the frame
   @return bool - true = frame captured, false = capture failed
*/
bool Camera::CaptureStream(uint8_t **io_buf, size_t *io_size, size_t *o_len) {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  ReturnFrameBufferToDriver();

  /* live video (WebRTC): the stream gets the JPEG of the YUV frame of the video */
  if (true == LiveVideo) {
    uint8_t *jpg = NULL;
    size_t jpg_len = 0;
    uint16_t w = 0, h = 0;
    bool ret = LiveCaptureJpeg(&jpg, &jpg_len, &w, &h);
    if (true == ret) {
      if (*io_size < jpg_len) {
        heap_caps_free(*io_buf);
        *io_size = jpg_len + (jpg_len / 4);
        *io_buf = (uint8_t *)heap_caps_malloc(*io_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      }
      if (NULL != *io_buf) {
        memcpy(*io_buf, jpg, jpg_len);
        *o_len = jpg_len;
      } else {
        *io_size = 0;
        ret = false;
      }
    }
    free(jpg);
    xSemaphoreGive(frameBufferSemaphore);
    return ret;
  }

  const int maxAttempts = 5;
  for (int attempts = 0; attempts < maxAttempts; ) {
    FrameBuffer = esp_camera_fb_get();
    FrameBufferHeld = (NULL != FrameBuffer);
    if (NULL == FrameBuffer) {
      log->AddEvent(LogLevel_Error, F("Camera capture failed! stream"));
      break;
    }

    /* frames captured before the change of the frame size */
    if (StreamSkipFrames > 0) {
      StreamSkipFrames--;
      ReturnFrameBufferToDriver();
      continue;
    }

    /* check if photo is correctly saved */
    if (FrameBuffer->len > 100) {
      break;
    }
    ReturnFrameBufferToDriver();
    attempts++;
  }

  if (false == FrameBufferHeld) {
    log->AddEvent(LogLevel_Error, F("Failed to capture a valid stream frame"));
    xSemaphoreGive(frameBufferSemaphore);
    return false;
  }

  /* apply digital zoom (centre crop) so the live stream is zoomed too */
  ApplySoftwareZoom();

  /* EXIF header for the rotated image, it replaces the beginning of the JPEG data (up to offset). Not PhotoExifData, it belongs to the photo */
  PhotoExifData_t exif = { NULL, 0, 0 };
#if (true == CAMERA_EXIF_ROTATION_STREAM)
  if (1 != GetExifOrientationTag()) { /* 1 = image rotation 0 degree */
    update_exif_from_cfg(GetExifOrientationTag());
    get_exif_header(FrameBuffer, &exif.header, &exif.len);
    exif.offset = get_jpeg_data_offset(FrameBuffer);
    if ((NULL == exif.header) || (exif.offset > FrameBuffer->len)) {
      exif = { NULL, 0, 0 };
    }
  }
#endif

  /* copy for the stream. 25 % reserve, the size of the JPEG changes with the scene */
  const size_t len = exif.len + FrameBuffer->len - exif.offset;
  if (*io_size < len) {
    heap_caps_free(*io_buf);
    *io_size = len + (len / 4);
    *io_buf = (uint8_t *)heap_caps_malloc(*io_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  bool ret = (NULL != *io_buf);
  if (true == ret) {
    if (NULL != exif.header) {
      memcpy(*io_buf, exif.header, exif.len);
    }
    memcpy(*io_buf + exif.len, FrameBuffer->buf + exif.offset, FrameBuffer->len - exif.offset);
    *o_len = len;
  } else {
    *io_size = 0;
    log->AddEvent(LogLevel_Error, F("Failed to allocate memory for the stream"));
  }

  ReturnFrameBufferToDriver();
  xSemaphoreGive(frameBufferSemaphore);
  return ret;
}

/**
   @brief Capture Return Frame Buffer
   @param none
   @return none
*/
void Camera::CaptureReturnFrameBuffer() {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  ReturnFrameBufferToDriver();
  xSemaphoreGive(frameBufferSemaphore);
}

/**
   @brief Return the frame buffer to the camera driver, only when it is held (taken by esp_camera_fb_get() and not returned yet).
          The driver marks a returned buffer as free and writes the next frame into it. When a buffer, which is not held, is returned
          again, the driver overwrites the frame waiting in its queue, and the next esp_camera_fb_get() gets a corrupted frame
          (camera has only one frame buffer). Call with frameBufferSemaphore taken.
   @param none
   @return none
*/
void Camera::ReturnFrameBufferToDriver() {
  if ((true == FrameBufferHeld) && (NULL != FrameBuffer)) {
    esp_camera_fb_return(FrameBuffer);
  }
  FrameBufferHeld = false;
}

/**
   @brief Frame for one client of the stream. All clients share the captured frames: a new frame is captured only when the client
          has sent the last one already, otherwise the client gets a copy of the last frame. A slow client skips frames, and the
          camera captures each frame only once, also with several clients
   @param uint32_t * - number of the last frame of the client (0 = none yet), set to the number of the copied frame
   @param uint8_t ** - buffer of the client in PSRAM, allocated or enlarged here. The caller releases it with heap_caps_free()
   @param size_t * - size of the buffer of the client
   @param size_t * - length of the frame
   @return bool - true = frame copied, false = capture failed or no memory
*/
bool Camera::StreamGetFrame(uint32_t *io_id, uint8_t **io_buf, size_t *io_size, size_t *o_len) {
  xSemaphoreTake(streamSemaphore, portMAX_DELAY);
  bool ret = true;
  if ((0 == StreamJpegLen) || (*io_id == StreamFrameId)) {
    ret = CaptureStream(&StreamJpeg, &StreamJpegSize, &StreamJpegLen);
    if (true == ret) {
      StreamFrameId++;
      /* frame rate and size of the camera, a slow client gets less frames */
      const uint32_t now = (uint32_t)micros();
      if (0 != StreamFrameMicros) {
        const uint32_t frame_time = now - StreamFrameMicros;
        StreamSetFrameFps(1000000.0 / ((frame_time > 0) ? frame_time : 1));
      }
      StreamFrameMicros = (0 != now) ? now : 1;
      StreamSetFrameSize(StreamJpegLen / 1024);
    } else {
      StreamJpegLen = 0;
    }
  }

  if (true == ret) {
    /* 25 % reserve, the size of the JPEG changes with the scene */
    if (*io_size < StreamJpegLen) {
      heap_caps_free(*io_buf);
      *io_size = StreamJpegLen + (StreamJpegLen / 4);
      *io_buf = (uint8_t *)heap_caps_malloc(*io_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (NULL != *io_buf) {
      memcpy(*io_buf, StreamJpeg, StreamJpegLen);
      *o_len = StreamJpegLen;
      *io_id = StreamFrameId;
    } else {
      *io_size = 0;
      ret = false;
      log->AddEvent(LogLevel_Error, F("Failed to allocate memory for the stream client"));
    }
  }
  xSemaphoreGive(streamSemaphore);
  return ret;
}

/**
   @brief Start the stream for one more client. The first client switches the sensor to the frame size of the stream
   @param none
   @return bool - true = stream started, false = STREAM_MAX_CLIENTS clients run already
*/
bool Camera::StartStream() {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  const bool ret = (StreamClients < STREAM_MAX_CLIENTS);
  if (true == ret) {
    StreamClients++;
    if (1 == StreamClients) {
      ReturnFrameBufferToDriver();
      StreamSkipFrames = (true == SetSensorStreamSize(true)) ? 2 : 0;
    }
  }
  const uint8_t clients = StreamClients;
  xSemaphoreGive(frameBufferSemaphore);

  if (true == ret) {
    log->AddEvent(LogLevel_Info, F("Camera video stream: on, clients: "), String(clients));
  } else {
    log->AddEvent(LogLevel_Warning, F("Camera video stream: too many clients: "), String(clients));
  }
  return ret;
}

/**
   @brief Stop the stream for one client. The last client switches the sensor back to the frame size of the photo and requests a new photo
   @param none
   @return none
*/
void Camera::StopStream() {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  if (StreamClients > 0) {
    StreamClients--;
  }
  const uint8_t clients = StreamClients;
  if (0 == clients) {
    ReturnFrameBufferToDriver();
    PhotoSettle = SetSensorStreamSize(false);
    CaptureRequest = true;
  }
  xSemaphoreGive(frameBufferSemaphore);

  if (0 == clients) {
    /* the shared frame is not needed anymore. A new client captures a new frame */
    xSemaphoreTake(streamSemaphore, portMAX_DELAY);
    heap_caps_free(StreamJpeg);
    StreamJpeg = NULL;
    StreamJpegSize = 0;
    StreamJpegLen = 0;
    StreamFrameMicros = 0;
    xSemaphoreGive(streamSemaphore);
    log->AddEvent(LogLevel_Info, F("Camera video stream: off"));
  } else {
    log->AddEvent(LogLevel_Info, F("Camera video stream: client stopped, clients: "), String(clients));
  }
}

/**
   @brief Frame size for the sensor. The frame buffer is allocated for the photo, the stream can use only the same or a smaller size
   @param none
   @return framesize_t - frame size
*/
framesize_t Camera::GetSensorFrameSize() {
  if (true == LiveVideo) {
    return WEBRTC_VIDEO_FRAMESIZE;
  }
  if ((true == SensorStreamSize) && (StreamFrameSize <= FRAME_SIZE_VALUE_MAX) && (0 != (GetStreamFrameSizeSupported() & (1 << StreamFrameSize)))) {
    return TransformFrameSizeDataType(StreamFrameSize);
  }
  return TFrameSize;
}

/**
   @brief Set the sensor to the frame size of the stream or of the photo. Call with frameBufferSemaphore taken and the frame buffer returned
   @param bool - true = stream, false = photo
   @return bool - true = frame size changed, next frames can still have the old size
*/
bool Camera::SetSensorStreamSize(bool i_stream) {
  framesize_t old_size = GetSensorFrameSize();
  SensorStreamSize = i_stream;
  framesize_t new_size = GetSensorFrameSize();
  if ((old_size == new_size) || (NULL == sensor)) {
    return false;
  }
  sensor->set_framesize(sensor, new_size);
  return true;
}

/**
   @brief Frame sizes for the stream: supported by the sensor, and not bigger than the photo
   @param none
   @return uint16_t - bit = frame size value from the web
*/
uint16_t Camera::GetStreamFrameSizeSupported() {
  /* MEGA_CCM is set up only during the init */
  if (true == MegaCcmSensor) {
    return 0;
  }
  uint16_t ret = 0;
  for (uint8_t i = 0; i <= FRAME_SIZE_VALUE_MAX; i++) {
    framesize_t size = TransformFrameSizeDataType(i);
    if ((0 != (FrameSizeSupported & (1 << i))) && (resolution[size].width <= resolution[TFrameSize].width) && (resolution[size].height <= resolution[TFrameSize].height)) {
      ret |= (1 << i);
    }
  }
  return ret;
}

/**
   @brief Set and save the frame size of the stream, also while it runs
   @param uint8_t - value from the web, STREAM_FRAME_SIZE_PHOTO = same as the photo
   @return none
*/
void Camera::SetStreamFrameSize(uint8_t i_data) {
  if ((STREAM_FRAME_SIZE_PHOTO != i_data) && ((i_data > FRAME_SIZE_VALUE_MAX) || (0 == (GetStreamFrameSizeSupported() & (1 << i_data))))) {
    log->AddEvent(LogLevel_Warning, F("Resolution not supported for the stream: "), String(i_data));
    return;
  }

  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  ReturnFrameBufferToDriver();
  SetSensorStreamSize(false);
  StreamFrameSize = i_data;
  if (StreamClients > 0) {
    SetSensorStreamSize(true);
    StreamSkipFrames = 2;
  }
  xSemaphoreGive(frameBufferSemaphore);

  config->SaveStreamFrameSize(i_data);
}

/**
   @brief Get the frame size of the stream
   @param none
   @return uint8_t - value from the web, STREAM_FRAME_SIZE_PHOTO = same as the photo, also when the saved size is bigger than the photo
*/
uint8_t Camera::GetStreamFrameSize() {
  if ((StreamFrameSize <= FRAME_SIZE_VALUE_MAX) && (0 != (GetStreamFrameSizeSupported() & (1 << StreamFrameSize)))) {
    return StreamFrameSize;
  }
  return STREAM_FRAME_SIZE_PHOTO;
}

/**
   @brief Copy the captured photo and its EXIF header to PSRAM (GetPhotoFb(), GetPhotoExifData()). Sending takes several seconds,
          and the stream uses the only frame buffer of the camera in the meantime. Call with frameBufferSemaphore taken
   @param none
   @return bool - true = copy created, false = not enough memory
*/
bool Camera::KeepPhoto() {
  if ((false == FrameBufferHeld) || (0 == FrameBuffer->len)) {
    return false;
  }

  /* 25 % reserve, the size of the JPEG changes with the scene */
  uint8_t *buf = PhotoFb.buf;
  if (PhotoFbSize < FrameBuffer->len) {
    heap_caps_free(buf);
    PhotoFbSize = FrameBuffer->len + (FrameBuffer->len / 4);
    buf = (uint8_t *)heap_caps_malloc(PhotoFbSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  PhotoFb = *FrameBuffer;
  PhotoFb.buf = buf;
  if (NULL == buf) {
    PhotoFbSize = 0;
    PhotoFb.len = 0;
    log->AddEvent(LogLevel_Error, F("Failed to allocate memory for the photo"));
    return false;
  }
  memcpy(buf, FrameBuffer->buf, FrameBuffer->len);

  /* the header from get_exif_header() is static, the stream changes it. Without the copy the photo is sent without EXIF */
  if (NULL != PhotoExifData.header) {
    if (PhotoExifBufSize < PhotoExifData.len) {
      heap_caps_free(PhotoExifBuf);
      PhotoExifBufSize = PhotoExifData.len;
      PhotoExifBuf = (uint8_t *)heap_caps_malloc(PhotoExifBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (NULL != PhotoExifBuf) {
      memcpy(PhotoExifBuf, PhotoExifData.header, PhotoExifData.len);
    } else {
      PhotoExifBufSize = 0;
    }
    PhotoExifData.header = PhotoExifBuf;
  }
  return true;
}

/**
   @brief JPEG (software) of the next YUV frame of the live video. Call with frameBufferSemaphore taken
   @param uint8_t ** - JPEG, allocated by frame2jpg(), the caller releases it with free()
   @param size_t * - JPEG length
   @param uint16_t * - width
   @param uint16_t * - height
   @return bool - true = OK
*/
bool Camera::LiveCaptureJpeg(uint8_t **o_jpg, size_t *o_len, uint16_t *o_w, uint16_t *o_h) {
  *o_jpg = NULL;
  *o_len = 0;
  camera_fb_t *fb = esp_camera_fb_get();
  if (NULL == fb) {
    return false;
  }
  *o_w = fb->width;
  *o_h = fb->height;
  bool ret = frame2jpg(fb, WEBRTC_LIVE_JPEG_QUALITY, o_jpg, o_len);
  esp_camera_fb_return(fb);
  if (false == ret) {
    free(*o_jpg);
    *o_jpg = NULL;
    *o_len = 0;
  }
  return ret;
}

/**
   @brief Init of the camera driver for the live video: YUV422, WEBRTC_VIDEO_FRAMESIZE, two frame buffers. Without the restart after an error
   @param none
   @return bool - true = OK
*/
bool Camera::InitLiveVideoModule() {
  camera_config_t cfg = CameraConfig;
  cfg.pixel_format = PIXFORMAT_YUV422;
  cfg.frame_size = WEBRTC_VIDEO_FRAMESIZE;
  cfg.fb_count = 2;
  cfg.grab_mode = CAMERA_GRAB_LATEST;
  cfg.fb_location = CAMERA_FB_IN_PSRAM;
  cfg.xclk_freq_hz = 20000000;  /* the PLL setting in StartLiveVideo() is measured with 20 MHz (experiments/h264-test) */
  esp_err_t err = esp_camera_init(&cfg);
  for (uint8_t i = 1; (ESP_OK != err) && (i < CAMERA_INIT_ATTEMPTS); i++) {
    log->AddEvent(LogLevel_Warning, "Camera init for the live video failed. Error: " + String(err, HEX) + ", init again");
    delay(CAMERA_INIT_RETRY_DELAY);
    err = esp_camera_init(&cfg);
  }
  if (ESP_OK != err) {
    log->AddEvent(LogLevel_Error, F("Camera init for the live video failed. Error: "), String(err, HEX));
    return false;
  }
  sensor = esp_camera_sensor_get();
  return (NULL != sensor);
}

/**
   @brief Start the live video (WebRTC): the sensor switches to YUV422 with WEBRTC_VIDEO_FRAMESIZE. The photo, the timelapse and the
          MJPEG stream get the JPEG of the YUV frame in the meantime. Takes about 1 s (init, settings, autofocus firmware)
   @param none
   @return bool - true = the live video runs
*/
bool Camera::StartLiveVideo() {
  if (true == MegaCcmSensor) {
    LiveVideoPending = false;
    log->AddEvent(LogLevel_Warning, F("Live video: not supported with the MEGA_CCM sensor"));
    return false;
  }
  const uint32_t wait_start = millis();
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  LiveVideoPending = false;
  if (true == LiveVideo) {
    xSemaphoreGive(frameBufferSemaphore);
    return true;
  }
  const uint32_t start = millis();
  ReturnFrameBufferToDriver();
  esp_camera_deinit();
  FrameBufferHeld = false;
  FrameBuffer = NULL;
  delay(50);
  if (false == InitLiveVideoModule()) {
    /* back to the photo mode */
    ReinitLocked();
    xSemaphoreGive(frameBufferSemaphore);
    return false;
  }
  LiveVideo = true;
  ApplyCameraCfg();
  InitAutofocus();
  /* OV5640: the driver clocks the sensor in YUV mode slowly (QVGA 7.9 fps). SYSCLK 48 MHz, PCLK 16 MHz = 23.7 fps at 320x240.
     After ApplyCameraCfg(): set_framesize() sets the PLL of the driver again */
  if ((OV5640_PID == sensor->id.PID) && (NULL != sensor->set_pll)) {
    sensor->set_pll(sensor, 0, 24, 1, 0, 1, 1, 1, 6);
  }
  StreamSkipFrames = 2;
  xSemaphoreGive(frameBufferSemaphore);
  log->AddEvent(LogLevel_Info, "Live video: camera in YUV " + String(WEBRTC_VIDEO_WIDTH) + "x" + String(WEBRTC_VIDEO_HEIGHT) + ", " + String(millis() - start) + " ms (waited for the camera " + String(start - wait_start) + " ms)");
  return true;
}

/**
   @brief Stop the live video: the camera returns to the photo mode (JPEG, frame size and quality of the configuration), a new photo is requested
   @param none
   @return none
*/
void Camera::SetLiveVideoPending(bool i_data) {
  LiveVideoPendingMillis = millis();
  LiveVideoPending = i_data;
}

/**
   @brief A live video request is waiting for the camera. Only for a few seconds: a request that does not start the
          live video (the camera was already live, the offer failed) must not stop the photos
   @return bool - true = pending
*/
bool Camera::IsLiveVideoPending() {
  if ((true == LiveVideoPending) && ((millis() - LiveVideoPendingMillis) > LIVE_VIDEO_PENDING_TIMEOUT)) {
    LiveVideoPending = false;
  }
  return LiveVideoPending;
}

void Camera::StopLiveVideo() {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  if (false == LiveVideo) {
    xSemaphoreGive(frameBufferSemaphore);
    return;
  }
  const uint32_t start = millis();
  LiveVideo = false;
  LiveVideoPending = false;
  ReinitLocked();
  PhotoSettle = true;
  CaptureRequest = true;
  xSemaphoreGive(frameBufferSemaphore);
  log->AddEvent(LogLevel_Info, "Live video: camera back in the photo mode, " + String(millis() - start) + " ms");
}

/**
   @brief Next frame of the live video as I420 (YUV 4:2:0 planar) for the H.264 encoder. The chroma of the even lines
   @param uint8_t * - output buffer, width * height * 3 / 2 B
   @param uint16_t - width
   @param uint16_t - height
   @return bool - true = frame copied, false = no live video, no frame or other frame size
*/
bool Camera::LiveVideoGetFrameI420(uint8_t *o_buf, uint16_t i_w, uint16_t i_h) {
  xSemaphoreTake(frameBufferSemaphore, portMAX_DELAY);
  bool ret = false;
  if (true == LiveVideo) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (NULL != fb) {
      if ((fb->width == i_w) && (fb->height == i_h) && (PIXFORMAT_YUV422 == fb->format) && (fb->len >= ((size_t)i_w * i_h * 2))) {
        const uint8_t *src = fb->buf;
        uint8_t *y = o_buf;
        uint8_t *u = o_buf + ((size_t)i_w * i_h);
        uint8_t *v = u + ((size_t)(i_w / 2) * (i_h / 2));
        for (uint16_t row = 0; row < i_h; row++) {
          const uint8_t *p = src + ((size_t)row * i_w * 2);
          if (0 == (row & 1)) {
            for (uint16_t x = 0; x < i_w; x += 2) {
              *y++ = p[0];
              *u++ = p[1];
              *y++ = p[2];
              *v++ = p[3];
              p += 4;
            }
          } else {
            for (uint16_t x = 0; x < i_w; x += 2) {
              *y++ = p[0];
              *y++ = p[2];
              p += 4;
            }
          }
        }
        ret = true;
      }
      esp_camera_fb_return(fb);
    }
  }
  xSemaphoreGive(frameBufferSemaphore);
  return ret;
}

/**
   @brief Live video (WebRTC session) runs
   @param none
   @return bool - true = the sensor is in the YUV mode of the live video
*/
bool Camera::GetLiveVideo() {
  return LiveVideo;
}

/**
   @brief The last photo is from the live video (frame size of the video, not of the configuration)
   @param none
   @return bool - true = from the live video
*/
bool Camera::GetPhotoFromLiveVideo() {
  return PhotoFromLiveVideo;
}

/**
   @brief Get ID of the last photo, changes with every captured photo
   @param none
   @return uint32_t - ID, 0 = no photo
*/
uint32_t Camera::GetPhotoId() {
  return PhotoId;
}

/**
   @brief Get age of the last photo. Does not need the NTP time
   @param none
   @return uint32_t - age [ms]
*/
uint32_t Camera::GetPhotoAge() {
  return millis() - PhotoMillis;
}

/**
   @brief Get Stream Status
   @param none
   @return bool - true = on, false = off
*/
bool Camera::GetStreamStatus() {
  return (StreamClients > 0);
}

/**
   @brief Get the count of the running streams (clients of the live view)
   @param none
   @return uint8_t - count of the clients
*/
uint8_t Camera::GetStreamClients() {
  return StreamClients;
}

bool Camera::GetCameraCaptureSuccess() {
  return CameraCaptureSuccess;
}

/**
   @brief Set Frame Size
   @param uint16_t - frame size
   @return none
*/
void Camera::StreamSetFrameSize(uint16_t i_data) {
  StreamAverageSize = (StreamAverageSize + i_data) / 2;
}

/**
   @brief Set average Frame Fps
   @param float - frame fps
   @return none
*/
void Camera::StreamSetFrameFps(float i_data) {
  StreamAverageFps = (StreamAverageFps > 0.0) ? ((StreamAverageFps + i_data) / 2.0) : i_data;
}

/**
   @brief Get average stream Frame Size
   @param none
   @return uint16_t - frame size
*/
uint16_t Camera::StreamGetFrameAverageSize() {
  return StreamAverageSize;
}

/**
   @brief Get average stream Frame Fps
   @param none
   @return float - frame fps
*/
float Camera::StreamGetFrameAverageFps() {
  return StreamAverageFps;
}

/**
   @brief Clear Frame Data
   @param none
   @return none
*/
void Camera::StreamClearFrameData() {
  StreamAverageFps = 0.0;
  StreamAverageSize = 0;
}

/**
   @brief Get Photo
   @param none
   @return String - photo
*/
String Camera::GetPhoto() {
  Photo = "";
  for (size_t i = 0; i < FrameBuffer->len; i++) {
    Photo += (char)FrameBuffer->buf[i];
  }
  return Photo;
}

/**
   @brief Get the copy of the photo created by KeepPhoto()
   @param none
   @return camera_fb_t* - photo frame buffer
*/
camera_fb_t* Camera::GetPhotoFb() {
  return &PhotoFb;
}

/**
   @brief Get Photo Exif Data
   @param none
   @return PhotoExifData_t* - photo exif data
*/
PhotoExifData_t* Camera::GetPhotoExifData() {
  return &PhotoExifData;
}

/**
   @brief Copy Photo
   @param camera_fb_t* - pointer to camera_fb_t
   @return none
*/
void Camera::CopyPhoto(camera_fb_t* i_data) {
  *i_data = *FrameBuffer;
}

/**
   @brief Copy the last photo (EXIF header + JPEG data) to PSRAM under the frame buffer semaphore.
          The copy is sent by the web server, the photo task can capture a new photo during sending
   @param uint8_t ** - pointer to the copy of the photo. The caller releases it with heap_caps_free()
   @param size_t * - length of the copy
   @param uint32_t - maximum waiting for the frame buffer semaphore [ms]
   @return bool - true = copy created
*/
bool Camera::CopyPhoto(uint8_t **o_buf, size_t *o_len, uint32_t i_timeout) {
  *o_buf = NULL;
  *o_len = 0;

  if (pdTRUE != xSemaphoreTake(frameBufferSemaphore, pdMS_TO_TICKS(i_timeout))) {
    return false;
  }

  if ((true == CameraCaptureSuccess) && (NULL != PhotoFb.buf) && (PhotoFb.len > 0)) {
    /* EXIF header replaces the beginning of the JPEG data (up to offset) */
    bool exif = ((NULL != PhotoExifData.header) && (PhotoExifData.offset <= PhotoFb.len));
    size_t exif_len = (true == exif) ? PhotoExifData.len : 0;
    size_t jpeg_offset = (true == exif) ? PhotoExifData.offset : 0;
    size_t len = exif_len + PhotoFb.len - jpeg_offset;

    uint8_t *buf = (uint8_t *)heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (NULL != buf) {
      if (true == exif) {
        memcpy(buf, PhotoExifData.header, exif_len);
      }
      memcpy(buf + exif_len, PhotoFb.buf + jpeg_offset, PhotoFb.len - jpeg_offset);
      *o_buf = buf;
      *o_len = len;
    }
  }

  xSemaphoreGive(frameBufferSemaphore);
  return (NULL != *o_buf);
}

/**
   @brief Copy Photo
   @param String* - pointer to string
   @return none
*/
void Camera::CopyPhoto(String* i_data) {
  Photo = "";
  for (size_t i = 0; i < FrameBuffer->len; i++) {
    Photo += (char)FrameBuffer->buf[i];
  }
  *i_data = Photo;
}

/**
 * @brief Copy photo from frame buffer to string array with range
 * 
 * @param i_data - pointer to string 
 * @param i_from - start index
 * @param i_to - end index
 */
void Camera::CopyPhoto(String* i_data, int i_from, int i_to) {
  *i_data = "";

  for (int i = i_from; i < i_to; i++) {
    *i_data += (char)FrameBuffer->buf[i];
  }
}

/**
 * @brief Copy photo from frame buffer to char array with range
 * 
 * @param i_data - pointer to char array
 * @param i_from - start index
 * @param i_to - end index
 */
void Camera::CopyPhoto(char* i_data, int i_from, int i_to) {
  int length = i_to - i_from;
  memcpy(i_data, FrameBuffer->buf + i_from, length);
  i_data[length + 1] = '\0';
}

/**
 * @brief Get Photo Size
 * 
 * @return int - photo size
 */
int Camera::GetPhotoSize() {
  log->AddEvent(LogLevel_Verbose, F("Photo size: "), String(FrameBuffer->len));
  return (int)FrameBuffer->len;
}

/**
   @brief Set Photo Quality. The camera module is reinitialized by the photo task (ProcessReinitRequest())
   @param uint8_t - photo quality
   @return none
*/
void Camera::SetPhotoQuality(uint8_t i_data) {
  config->SavePhotoQuality(i_data);
  PhotoQuality = i_data;
  ReinitRequest = true;
}

/**
   @brief Set Frame Size. The camera module is reinitialized by the photo task (ProcessReinitRequest())
   @param uint8_t - frame size
   @return none
*/
void Camera::SetFrameSize(uint8_t i_data) {
  if ((i_data > FRAME_SIZE_VALUE_MAX) || (0 == (FrameSizeSupported & (1 << i_data)))) {
    log->AddEvent(LogLevel_Warning, F("Resolution not supported by this camera: "), String(i_data));
    return;
  }
  config->SaveFrameSize(i_data);
  FrameSize = i_data;
  TFrameSize = TransformFrameSizeDataType(i_data);
  /* the max zoom depends on the framesize - re-clamp so a smaller framesize
     can't leave the zoom above its new safe maximum */
  SetZoom(zoom);
  ReinitRequest = true;
}

/**
   @brief Set Brightness
   @param int8_t - brightness
   @return none
*/
void Camera::SetBrightness(int8_t i_data) {
  config->SaveBrightness(i_data);
  brightness = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Contrast
   @param int8_t - contrast
   @return none
*/
void Camera::SetContrast(int8_t i_data) {
  config->SaveContrast(i_data);
  contrast = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Saturation
   @param int8_t - saturation
   @return none
*/
void Camera::SetSaturation(int8_t i_data) {
  config->SaveSaturation(i_data);
  saturation = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic white balance
   @param bool - automatic white balance
   @return none
*/
void Camera::SetAwb(bool i_data) {
  config->SaveAwb(i_data);
  awb = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic white balance gain
   @param bool - automatic white balance gain
   @return none
*/
void Camera::SetAwbGain(bool i_data) {
  config->SaveAwbGain(i_data);
  awb_gain = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic white balance mode
   @param uint8_t - automatic white balance mode
   @return none
*/
void Camera::SetAwbMode(uint8_t i_data) {
  config->SaveAwbMode(i_data);
  wb_mode = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic exposure control 2
   @param bool - automatic exposure control 2
   @return none
*/
void Camera::SetAec2(bool i_data) {
  config->SaveAec2(i_data);
  aec2 = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic exposure level
   @param int8_t - automatic exposure level
   @return none
*/
void Camera::SetAeLevel(int8_t i_data) {
  config->SaveAeLevel(i_data);
  ae_level = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic exposition control value
   @param uint16_t - automatic exposure control value
   @return none
*/
void Camera::SetAecValue(uint16_t i_data) {
  config->SaveAecValue(i_data);
  aec_value = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Gain Ctrl
   @param bool - gain ctrl
   @return none
*/
void Camera::SetGainCtrl(bool i_data) {
  config->SaveGainCtrl(i_data);
  gain_ctrl = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set automatic gain control gain
   @param uint8_t - automatic gain control gain
   @return none
*/
void Camera::SetAgcGain(uint8_t i_data) {
  config->SaveAgcGain(i_data);
  agc_gain = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set bad pixel correction
   @param bool - bad pixel correction
   @return none
*/
void Camera::SetBpc(bool i_data) {
  config->SaveBpc(i_data);
  bpc = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set white pixel correction
   @param bool - white pixel correction
   @return none
*/
void Camera::SetWpc(bool i_data) {
  config->SaveWpc(i_data);
  wpc = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Raw Gama
   @param bool - raw gama
   @return none
*/
void Camera::SetRawGama(bool i_data) {
  config->SaveRawGama(i_data);
  raw_gama = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set horizontal Mirror
   @param bool - horizontal mirror
   @return none
*/
void Camera::SetHMirror(bool i_data) {
  config->SaveHmirror(i_data);
  hmirror = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set V Flip
   @param bool - vflip
   @return none
*/
void Camera::SetVFlip(bool i_data) {
  config->SaveVflip(i_data);
  vflip = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Lens correction
   @param bool - lens correction
   @return none
*/
void Camera::SetLensC(bool i_data) {
  config->SaveLensCorrect(i_data);
  lensc = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Exposure Ctrl
   @param bool - exposure ctrl
   @return none
*/
void Camera::SetExposureCtrl(bool i_data) {
  config->SaveExposureCtrl(i_data);
  exposure_ctrl = i_data;
  ApplyCameraCfg();
}

/**
   @brief Set Camera Flash Enable
   @param bool - flash enable/disable
   @return none
*/
void Camera::SetCameraFlashEnable(bool i_data) {
  config->SaveCameraFlashEnable(i_data);
  CameraFlashEnable = i_data;
}

/**
   @brief Set Camera Flash Time
   @param uint16_t - flash time
   @return none
*/
void Camera::SetCameraFlashTime(uint16_t i_data) {
  config->SaveCameraFlashTime(i_data);
  CameraFlashTime = i_data;
}

void Camera::SetCameraImageRotation(uint8_t i_data) {
  config->SaveCameraImageExifRotation(i_data);
  imageExifRotation = i_data;
  ApplyCameraCfg();  /* 180 deg is applied by the sensor (mirror + flip) */
}

/**
   @brief True when the saved image rotation is 180 deg and it is done in the
          sensor (CAMERA_ROTATE_180_IN_SENSOR). 90/270 deg cannot be done by the
          sensor and stay EXIF-only (photos), so the stream and AVI are sideways.
   @return bool
*/
bool Camera::SensorRotates180() {
#if (true == CAMERA_ROTATE_180_IN_SENSOR)
  return (3 == imageExifRotation);  /* EXIF orientation 3 = 180 deg */
#else
  return false;
#endif
}

/**
   @brief EXIF orientation tag to write into photos: the saved rotation, except
          that a 180 deg rotation already done in the sensor is written as 1
          (normal), so viewers don't turn the photo back over.
   @return uint8_t - EXIF orientation (1, 3, 6 or 8)
*/
uint8_t Camera::GetExifOrientationTag() {
  return SensorRotates180() ? 1 : imageExifRotation;
}

/**
   @brief Get Photo Quality
   @param none
   @return uint8_t - photo quality
*/
uint8_t Camera::GetPhotoQuality() {
  return PhotoQuality;
}

/**
   @brief Get Frame Size
   @param none
   @return uint8_t - frame size
*/
uint8_t Camera::GetFrameSize() {
  return FrameSize;
}

/**
   @brief Get frame sizes supported by the sensor
   @param none
   @return uint16_t - bit mask, bit = frame size value from the web (0 - 320x240, ..., 8 - 1920x1080)
*/
uint16_t Camera::GetFrameSizeSupported() {
  return FrameSizeSupported;
}

/**
   @brief Get support of all camera settings by the sensor. MEGA_CCM supports only some of them (ApplyCameraCfg())
   @param none
   @return bool - true = all settings supported
*/
bool Camera::GetFullCfgSupported() {
  return !MegaCcmSensor;
}

/**
 * @brief transform framesize_t to uint16_t width
 * 
    FRAMESIZE_QVGA (320 x 240)
    FRAMESIZE_CIF (352 x 288)
    FRAMESIZE_VGA (640 x 480)
    FRAMESIZE_SVGA (800 x 600)
    FRAMESIZE_XGA (1024 x 768)
    FRAMESIZE_SXGA (1280 x 1024)
    FRAMESIZE_UXGA (1600 x 1200)
    FRAMESIZE_HD (1280 x 720)
    FRAMESIZE_FHD (1920 x 1080)
 * 
 * @return uint16_t 
 */
uint16_t Camera::GetFrameSizeWidth() {
  uint16_t ret = 0;

  switch (FrameSize) {
    case 0:
      ret = 320;
      break;
    case 1:
      ret = 352;
      break;
    case 2:
      ret = 640;
      break;
    case 3:
      ret = 800;
      break;
    case 4:
      ret = 1024;
      break;
    case 5:
      ret = 1280;
      break;
    case 6:
      ret = 1600;
      break;
    case 7:
      ret = 1280;
      break;
    case 8:
      ret = 1920;
      break;
    case 9:
      ret = 2048;
      break;
    case 10:
      ret = 2560;
      break;
    default:
      ret = 320;
      break;
  }

  return ret;
}

/**
 * @brief transform framesize_t to uint16_t height
 * 
    FRAMESIZE_QVGA (320 x 240)
    FRAMESIZE_CIF (352 x 288)
    FRAMESIZE_VGA (640 x 480)
    FRAMESIZE_SVGA (800 x 600)
    FRAMESIZE_XGA (1024 x 768)
    FRAMESIZE_SXGA (1280 x 1024)
    FRAMESIZE_UXGA (1600 x 1200)
    FRAMESIZE_HD (1280 x 720)
    FRAMESIZE_FHD (1920 x 1080)
 * 
 * @return uint16_t 
 */
uint16_t Camera::GetFrameSizeHeight() {
  uint16_t ret = 0;
  switch (FrameSize) {
    case 0:
      ret = 240;
      break;
    case 1:
      ret = 288;
      break;
    case 2:
      ret = 480;
      break;
    case 3:
      ret = 600;
      break;
    case 4:
      ret = 768;
      break;
    case 5:
      ret = 1024;
      break;
    case 6:
      ret = 1200;
      break;
    case 7:
      ret = 720;
      break;
    case 8:
      ret = 1080;
      break;
    case 9:
      ret = 1536;
      break;
    case 10:
      ret = 1920;
      break;
    default:
      ret = 240;
      break;
  }

  return ret;
}

/**
   @brief Get Brightness
   @param none
   @return int8_t - brightness
*/
int8_t Camera::GetBrightness() {
  return brightness;
}

/**
   @brief Get Contrast
   @param none
   @return int8_t - contrast
*/
int8_t Camera::GetContrast() {
  return contrast;
}

/**
   @brief Get Saturation
   @param none
   @return int8_t - saturation
*/
int8_t Camera::GetSaturation() {
  return saturation;
}

/**
   @brief Get Auto white balance status
   @param none
   @return bool - Auto white balance status
*/
bool Camera::GetAwb() {
  return awb;
}

/**
   @brief Get Auto white balance gain status
   @param none
   @return bool -  Auto white balance gain status
*/
bool Camera::GetAwbGain() {
  return awb_gain;
}

/**
   @brief Get Auto white balance mode
   @param none
   @return uint8_t - Auto white balance mode
*/
uint8_t Camera::GetAwbMode() {
  return wb_mode;
}

/**
   @brief Get automatic exposure control 2 status
   @param none
   @return bool - Automatic exposure control 2 status
*/
bool Camera::GetAec2() {
  return aec2;
}

/**
   @brief Get automatic exposure level
   @param none
   @return int8_t - Automatic exposure level
*/
int8_t Camera::GetAeLevel() {
  return ae_level;
}

/**
   @brief Get automatic exposure control value
   @param none
   @return uint16_t - Automatic exposure control value
*/
uint16_t Camera::GetAecValue() {
  return aec_value;
}

/**
   @brief Get Gain Ctrl status
   @param none
   @return bool - Gain control status
*/
bool Camera::GetGainCtrl() {
  return gain_ctrl;
}

/**
   @brief Get Agc Gaint
   @param none
   @return uint8_t - agc gain
*/
uint8_t Camera::GetAgcGaint() {
  return agc_gain;
}

/**
   @brief Get Bpc
   @param none
   @return bool - bpc status
*/
bool Camera::GetBpc() {
  return bpc;
}

/**
   @brief Get Wpc
   @param none
   @return bool - wpc status
*/
bool Camera::GetWpc() {
  return wpc;
}

/**
   @brief Get Raw Gama value
   @param none
   @return bool - raw gamma value
*/
bool Camera::GetRawGama() {
  return raw_gama;
}

/**
   @brief Get horizontal Mirror status
   @param none
   @return bool - horizontal mirror status
*/
bool Camera::GetHMirror() {
  return hmirror;
}

/**
   @brief Get vertical Flip status
   @param none
   @return bool - vertical flip status
*/
bool Camera::GetVFlip() {
  return vflip;
}

/**
   @brief Get Lens correction status
   @param none
   @return bool - lens correction status
*/
bool Camera::GetLensC() {
  return lensc;
}

/**
   @brief Get exposure control status
   @param none
   @return bool - exposure control status
*/
bool Camera::GetExposureCtrl() {
  return exposure_ctrl;
}

/**
   @brief Get Camera Flash Enable status
   @param none
   @return bool - camera flash enable status
*/
bool Camera::GetCameraFlashEnable() {
  return CameraFlashEnable;
}

/**
 * @brief Get camera flash time
 * @param none
 * @return uint16_t - camera flash time
 */
uint16_t Camera::GetCameraFlashTime() {
  return CameraFlashTime;
}

uint8_t Camera::GetCameraImageRotation() {
  return imageExifRotation;
}

/* EOF */