idf_component_register(SRCS  "spiffs.c" "main.c" 
                                        "deepdeck_tasks.c" 
                                        "keymap.c" 
                                        "keypress_handles.c" 
                                        "gesture_handles.c" 
                                        "server.c" 
                                        "server_nvs.c"
                                        "wifi_handles.c"
                    REQUIRES            "driver"
                                        "mbedtls"
                                        "spiffs" 
                                        "mdns"
                                        "bootloader"
                                        "esp_http_server" 
                                        "esp_timer"
                                        "mqtt_dd" 
                                        "battery" 
                                        "ble" 
                                        "oled" 
                                        "nvsfuncs" 
                                        "plugins" 
                                        "rotary_encoder" 
                                        "keys"
                                        "rgb_led" 
                                        "menu" 
                                        "bus" 
                                        "apds9960" 
                                        "uuid_master"
                    INCLUDE_DIRS "." EMBED_FILES "beta_web.bin")

                    spiffs_create_partition_image(www_0 ../spiffs_image FLASH_IN_PROJECT)

set(COMPONENT_REQUIRES driver bootloader_support)

option(DEEPDECK_BENCH "Enable temporary USB hardware fixture" OFF)
if(DEEPDECK_BENCH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DD_BENCH_USB=1)
endif()
