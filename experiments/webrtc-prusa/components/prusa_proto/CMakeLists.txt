# Socket.IO packets, nanopb string callbacks, nanopb and the Prusa protobuf messages: the files of the camera firmware, not copied
set(FW_SRC "${CMAKE_CURRENT_LIST_DIR}/../../../../ESP32_PrusaConnectCam/src")
idf_component_register(
  SRCS "${FW_SRC}/socketio/sio_packet.cpp" "${FW_SRC}/socketio/sio_pb.cpp"
       "${FW_SRC}/nanopb/pb_common.c" "${FW_SRC}/nanopb/pb_encode.c" "${FW_SRC}/nanopb/pb_decode.c"
       "${FW_SRC}/protobuf/prusa_cam.pb.c"
  INCLUDE_DIRS "${FW_SRC}/socketio" "${FW_SRC}/protobuf" "${FW_SRC}/nanopb"
)
