idf_component_register(SRCS "main.c" "prusa_sig.cpp"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES libpeer esp_h264 prusa_proto pthread esp_wifi esp_netif esp_event nvs_flash esp_http_server app_update esp_timer esp_psram mbedtls)
