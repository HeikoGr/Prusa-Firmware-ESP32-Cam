cmake_minimum_required(VERSION 3.22)
# the H.264 encoder of the h264 test (components/esp_h264, created by ../h264-test/setup-esp_h264.sh)
# and libpeer of the LAN test (the same vendored copy)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../h264-test/components" "${CMAKE_CURRENT_LIST_DIR}/../../idf/components/libpeer")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# libsrtp (sepfy/srtp) with GCC 15: unsigned int * / uint32_t * (both 32 bit) are no longer compatible
idf_build_set_property(C_COMPILE_OPTIONS "-Wno-error=incompatible-pointer-types" APPEND)
project(webrtc_prusa)
