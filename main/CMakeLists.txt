idf_component_register(SRCS "rgb_led.c" "app_main.c"
                    PRIV_REQUIRES mqtt nvs_flash esp_netif json driver led_strip
                    INCLUDE_DIRS ".")