#!/bin/sh
# Copies the Arduino libraries of the sketch to components/arduino_libs/lib. The same versions as fw_build.sh:
# ArduinoJson 7.4.3, ArduinoUniqueID 1.3.0, Async TCP 3.6.1, ESP Async WebServer 3.12.1, DHTNEW 0.5.5, WebSockets 2.7.2.
# ARDUINO_LIBS: folder with the installed libraries (arduino-cli "lib install", see fw_build.sh), default ../libraries
set -e
cd "$(dirname "$0")"
SRC="${ARDUINO_LIBS:-../libraries}"
DST=components/arduino_libs/lib
mkdir -p "$DST"
for lib in ArduinoJson ArduinoUniqueID Async_TCP ESP_Async_WebServer DHTNEW WebSockets; do
  if [ ! -d "$SRC/$lib" ]; then
    echo "missing: $SRC/$lib (install the libraries with fw_build.sh or set ARDUINO_LIBS)"
    exit 1
  fi
  rm -rf "$DST/$lib"
  cp -r "$SRC/$lib" "$DST/$lib"
  grep -h "^version=" "$DST/$lib/library.properties" | sed "s/^/$lib /"
done
