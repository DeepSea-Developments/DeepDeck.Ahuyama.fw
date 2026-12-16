# For more information about build system see
# https://docs.espressif.com/projects/esp-idf/en/latest/api-guides/build-system.html
# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)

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
