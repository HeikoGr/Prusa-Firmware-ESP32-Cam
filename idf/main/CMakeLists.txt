# the sources of the sketch: all .c/.cpp files in src/ (arduino-cli compiles them the same way), the .ino by main.cpp
set(SKETCH "${CMAKE_CURRENT_LIST_DIR}/../../ESP32_PrusaConnectCam")
file(GLOB_RECURSE SKETCH_SRCS "${SKETCH}/src/*.c" "${SKETCH}/src/*.cpp")
idf_component_register(
  SRCS "main.cpp" ${SKETCH_SRCS}
  INCLUDE_DIRS "." "${SKETCH}"
  PRIV_REQUIRES arduino_libs esp_driver_sdmmc sdmmc fatfs libpeer esp_h264 app_update espcoredump
)
# the same warnings as arduino-cli (Compiler warnings: default)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -Wno-misleading-indentation -Wno-error=misleading-indentation -Wno-unused-variable -Wno-unused-but-set-variable -Wno-missing-field-initializers -Wno-sign-compare)
