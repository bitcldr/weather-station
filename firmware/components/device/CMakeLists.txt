idf_component_register(SRCS clock_chip.cpp display.cpp keys.cpp motion.cpp power.cpp speaker.cpp storage.cpp INCLUDE_DIRS . REQUIRES lvgl__lvgl core
                       PRIV_REQUIRES waveshare__esp32_s3_touch_amoled_2_16 espressif__esp_codec_dev esp_driver_gpio esp_driver_i2c esp_timer nvs_flash)
