idf_component_register(SRCS  "main.c"
                                        "deepdeck_tasks.c" 
                                        "keymap.c" 
                                        "keypress_handles.c" 
                                        "gesture_handles.c" 
                                        "server.c" 
                                        "server_nvs.c"
                                        "wifi_handles.c"
                    REQUIRES            "driver"
                                        "mbedtls"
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
                    INCLUDE_DIRS ".")

set(ahuyama_html "${CMAKE_CURRENT_LIST_DIR}/../web-ahuyama/dist/deepdeck.html.gz")
if(NOT EXISTS "${ahuyama_html}")
    message(FATAL_ERROR "Run npm ci and npm run build in web-ahuyama first")
endif()
target_add_binary_data(${COMPONENT_LIB} "${ahuyama_html}" BINARY)

set(COMPONENT_REQUIRES driver bootloader_support)

option(DEEPDECK_BENCH "Enable temporary USB hardware fixture" OFF)
if(DEEPDECK_BENCH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DD_BENCH_USB=1)
endif()
