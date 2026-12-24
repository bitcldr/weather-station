idf_component_register(SRCS dns.cpp fetch.cpp http.cpp portal.cpp timesync.cpp wifi.cpp INCLUDE_DIRS . REQUIRES core
                       PRIV_REQUIRES esp_event esp_http_client esp_http_server esp_netif esp_timer esp_wifi json lwip mbedtls nvs_flash
                       EMBED_TXTFILES setup.html)
