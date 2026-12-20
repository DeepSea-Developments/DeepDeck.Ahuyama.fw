# For more information about build system see
# https://docs.espressif.com/projects/esp-idf/en/latest/api-guides/build-system.html
# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)

# Keep the IDF image descriptor, health endpoint and embedded editor in sync.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" PROJECT_VER LIMIT_COUNT 1)
if(DEEPDECK_BENCH)
    string(APPEND PROJECT_VER "T")
endif()
add_compile_definitions(DD_FIRMWARE_VERSION="${PROJECT_VER}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

add_compile_options(-Wno-error=missing-braces)
add_compile_options(-Wno-unused-variable)
add_compile_options(-Wno-error=format= -Wno-format)
if(DEEPDECK_CORE)
    add_compile_definitions(DEEPDECK_CORE)
endif()
if(DEEPDECK_USB_SETUP)
    add_compile_definitions(DEEPDECK_USB_SETUP)
endif()

project(DeepDeck)

message(STATUS "Building: root")
