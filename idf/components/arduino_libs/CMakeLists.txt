# The Arduino libraries of the sketch, in lib/ (created by ../../setup-libs.sh, the same versions as fw_build.sh)
set(LIBS "${CMAKE_CURRENT_LIST_DIR}/lib")
if(NOT EXISTS "${LIBS}/ArduinoJson")
  message(FATAL_ERROR "Arduino libraries missing: run idf/setup-libs.sh")
endif()
file(GLOB_RECURSE LIB_SRCS
  "${LIBS}/ArduinoUniqueID/src/*.cpp" "${LIBS}/Async_TCP/src/*.cpp" "${LIBS}/ESP_Async_WebServer/src/*.cpp"
  "${LIBS}/WebSockets/src/*.cpp")
file(GLOB DHT_SRCS "${LIBS}/DHTNEW/*.cpp")
list(APPEND LIB_SRCS ${DHT_SRCS})
idf_component_register(
  SRCS ${LIB_SRCS}
  INCLUDE_DIRS "${LIBS}/ArduinoJson/src" "${LIBS}/ArduinoUniqueID/src" "${LIBS}/Async_TCP/src" "${LIBS}/ESP_Async_WebServer/src"
               "${LIBS}/WebSockets/src" "${LIBS}/DHTNEW"
  REQUIRES arduino-esp32
  PRIV_REQUIRES esp_timer
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -w)
