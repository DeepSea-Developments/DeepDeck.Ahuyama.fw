idf_component_register(SRCS "bond_status.c" "keyboard.c" "hal_ble.c" "hid_dev.c" "hid_device_le_prf.c"
                       INCLUDE_DIRS "include" "${CMAKE_SOURCE_DIR}/main"
                       REQUIRES "bt" "battery" "esp_timer")

# ESP-IDF 5.1 Bluedroid exposes the live LE encryption flags in BTM.
# Keep this dependency private and use its own types and constants.
idf_component_get_property(bt_dir bt COMPONENT_DIR)
target_include_directories(${COMPONENT_LIB} PRIVATE
    "${bt_dir}/common/include"
    "${bt_dir}/host/bluedroid/common/include"
    "${bt_dir}/host/bluedroid/stack/include")
