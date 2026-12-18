#!/bin/sh
# Creates components/esp_h264: espressif/esp_h264 1.5.2 (openh264 2.2.0) (only the ESP32-S3 libraries) with the tuning hooks
# of esp_h264-tune.patch (threads, slices, adaptive quantization, YUV cache in internal RAM).
# Needs the ESP-IDF environment: . ~/esp/esp-idf-v6.1.1/export.sh
set -e
cd "$(dirname "$0")"
rm -rf components/esp_h264
idf.py add-dependency "espressif/esp_h264==1.5.2" >/dev/null
idf.py reconfigure >/dev/null
mkdir -p components
rsync -a --exclude 'sw/libs/esp32p4*' --exclude 'sw/libs/esp32s31*' --exclude examples --exclude test_apps \
      --exclude hw --exclude CHECKSUMS.json managed_components/espressif__esp_h264/ components/esp_h264/
patch -p1 < esp_h264-tune.patch
sed -i '/espressif\/esp_h264/d' main/idf_component.yml
rm -rf managed_components/espressif__esp_h264
idf.py reconfigure >/dev/null
echo "components/esp_h264 ready"
