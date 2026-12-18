idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "."
                       EMBED_TXTFILES "index.html"
                       PRIV_REQUIRES libpeer esp_h264 pthread esp_wifi esp_netif esp_event nvs_flash esp_http_server app_update esp_timer esp_psram)
