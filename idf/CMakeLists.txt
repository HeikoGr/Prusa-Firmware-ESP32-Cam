# Camera firmware as an ESP-IDF project: the Arduino core 4.0.0 as an ESP-IDF component (own sdkconfig), the sketch
# ../ESP32_PrusaConnectCam unchanged. Only for the XIAO ESP32-S3 Sense. See README.md
cmake_minimum_required(VERSION 3.22)
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.arduino;${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
# esp_h264 (created by ../experiments/h264-test/setup-esp_h264.sh)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../experiments/h264-test/components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# libsrtp (sepfy/srtp) with GCC 15: unsigned int * / uint32_t * (both 32 bit) are no longer compatible
idf_build_set_property(C_COMPILE_OPTIONS "-Wno-error=incompatible-pointer-types" APPEND)
# the defines of arduino-cli for the XIAO ESP32-S3 (boards.txt: USB mode hwcdc, CDC on boot, OPI PSRAM)
idf_build_set_property(COMPILE_DEFINITIONS "ARDUINO_XIAO_ESP32S3" APPEND)
idf_build_set_property(COMPILE_DEFINITIONS "ARDUINO_USB_MODE=1" APPEND)
idf_build_set_property(COMPILE_DEFINITIONS "ARDUINO_USB_CDC_ON_BOOT=1" APPEND)
idf_build_set_property(COMPILE_DEFINITIONS "BOARD_HAS_PSRAM" APPEND)
# live video over WebRTC (mcu_cfg.h WEBRTC_ENABLE): libpeer, esp_h264
idf_build_set_property(COMPILE_DEFINITIONS "WEBRTC_IDF_BUILD" APPEND)
# build_opt.h of the sketch
idf_build_set_property(COMPILE_DEFINITIONS "CONFIG_ASYNC_TCP_STACK_SIZE=8192" APPEND)
project(ESP32_PrusaConnectCam)
