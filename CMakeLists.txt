cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")

set(FDRP2040_USB_VID "0x1209" CACHE STRING "USB Vendor ID")
set(FDRP2040_USB_PID "0x0001" CACHE STRING "USB Product ID")

include(pico_sdk_import.cmake)

project(fdrp2040 C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(fdrp2040
    src/main.c
    src/usb/tusb_config_check.c
    src/usb/usb_descriptors.c
)

target_compile_definitions(fdrp2040 PRIVATE
    FDRP2040_USB_VID=${FDRP2040_USB_VID}
    FDRP2040_USB_PID=${FDRP2040_USB_PID}
)

target_include_directories(fdrp2040 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/src/usb
)

target_link_libraries(fdrp2040
    pico_stdlib
    pico_unique_id
    tinyusb_device
)

pico_enable_stdio_usb(fdrp2040 0)
pico_enable_stdio_uart(fdrp2040 0)

pico_add_extra_outputs(fdrp2040)
