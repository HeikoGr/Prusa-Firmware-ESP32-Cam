# libpeer (https://github.com/sepfy/libpeer, MIT), see README.md: without the MQTT/HTTP signaling and without usrsctp
file(GLOB LIBPEER_SRCS "${CMAKE_CURRENT_LIST_DIR}/src/*.c")
idf_component_register(
  SRCS ${LIBPEER_SRCS}
  INCLUDE_DIRS "src"
  REQUIRES mbedtls srtp esp_netif lwip
)
target_compile_definitions(${COMPONENT_LIB} PUBLIC
  CONFIG_USE_LWIP=1 CONFIG_IPV6=1 CONFIG_USE_USRSCTP=0 DISABLE_PEER_SIGNALING=1 LOG_REDIRECT=1
  CONFIG_DTLS_USE_ECDSA=1 CONFIG_STUN_KEEPALIVE_INTERVAL=5000 CONFIG_AUDIO_BUFFER_SIZE=8096 CONFIG_DATA_BUFFER_SIZE=102400 __BYTE_ORDER=__LITTLE_ENDIAN)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-format -Wno-unused-variable -Wno-unused-function -Wno-pointer-sign -Wno-discarded-qualifiers -Wno-incompatible-pointer-types -Wno-switch -Wno-unused-but-set-variable)
