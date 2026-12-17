cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")

set(FDRP2040_USB_VID "0x1209" CACHE STRING "USB Vendor ID")
set(FDRP2040_USB_PID "0x0001" CACHE STRING "USB Product ID")
set(FDRP2040_UP_GPIO "-1" CACHE STRING "User-presence GPIO (-1 = BOOTSEL)")

include(pico_sdk_import.cmake)

project(fdrp2040 C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(FDRP2040_SRC_DIR ${CMAKE_CURRENT_LIST_DIR}/fdrp2040/src)

add_executable(fdrp2040
    ${FDRP2040_SRC_DIR}/main.c
    ${FDRP2040_SRC_DIR}/usb/tusb_config_check.c
    ${FDRP2040_SRC_DIR}/usb/usb_descriptors.c
    ${FDRP2040_SRC_DIR}/ctaphid/ctaphid_frame.c
    ${FDRP2040_SRC_DIR}/ctaphid/ctaphid.c
    ${FDRP2040_SRC_DIR}/flash/crc32.c
    ${FDRP2040_SRC_DIR}/flash/flash_kv.c
    ${FDRP2040_SRC_DIR}/board/user_presence.c
)

target_compile_definitions(fdrp2040 PRIVATE
    FDRP2040_USB_VID=${FDRP2040_USB_VID}
    FDRP2040_USB_PID=${FDRP2040_USB_PID}
    FDRP2040_UP_GPIO=${FDRP2040_UP_GPIO}
)

target_include_directories(fdrp2040 PRIVATE
    ${FDRP2040_SRC_DIR}
    ${FDRP2040_SRC_DIR}/usb
)

target_link_libraries(fdrp2040
    pico_stdlib
    pico_unique_id
    pico_rand
    hardware_flash
    tinyusb_device
)

pico_enable_stdio_usb(fdrp2040 0)
pico_enable_stdio_uart(fdrp2040 0)

pico_add_extra_outputs(fdrp2040)
