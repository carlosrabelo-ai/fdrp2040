cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")

set(FDRP2040_USB_VID "0x1209" CACHE STRING "USB Vendor ID")
set(FDRP2040_USB_PID "0x0001" CACHE STRING "USB Product ID")
set(FDRP2040_UP_GPIO "-1" CACHE STRING "User-presence GPIO (-1 = BOOTSEL)")

# MbedTLS config filename; include path added on the firmware target.
set(PICO_MBEDTLS_CONFIG_FILE "mbedtls_config.h")

include(pico_sdk_import.cmake)

project(fdrp2040 C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(FDRP2040_SRC_DIR ${CMAKE_CURRENT_LIST_DIR}/fdrp2040/src)
set(MICRO_ECC_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/micro-ecc)
set(QCBOR_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/qcbor)

add_executable(fdrp2040
    ${FDRP2040_SRC_DIR}/main.c
    ${FDRP2040_SRC_DIR}/usb/tusb_config_check.c
    ${FDRP2040_SRC_DIR}/usb/usb_descriptors.c
    ${FDRP2040_SRC_DIR}/ctaphid/ctaphid_frame.c
    ${FDRP2040_SRC_DIR}/ctaphid/ctaphid.c
    ${FDRP2040_SRC_DIR}/flash/crc32.c
    ${FDRP2040_SRC_DIR}/flash/flash_kv.c
    ${FDRP2040_SRC_DIR}/board/user_presence.c
    ${FDRP2040_SRC_DIR}/crypto/crypto_hal.c
    ${FDRP2040_SRC_DIR}/ctap2/cbor_helpers.c
    ${FDRP2040_SRC_DIR}/ctap2/provision.c
    ${FDRP2040_SRC_DIR}/ctap2/ctap2.c
    ${FDRP2040_SRC_DIR}/ctap2/ctap2_make_credential.c
    ${FDRP2040_SRC_DIR}/ctap2/ctap2_get_assertion.c
    ${FDRP2040_SRC_DIR}/ctap2/ctap2_reset.c
    ${FDRP2040_SRC_DIR}/ctap2/clientpin.c
    ${FDRP2040_SRC_DIR}/cred/credential.c
    ${FDRP2040_SRC_DIR}/cred/resident.c
    ${MICRO_ECC_DIR}/uECC.c
    ${QCBOR_DIR}/src/UsefulBuf.c
    ${QCBOR_DIR}/src/qcbor_encode.c
    ${QCBOR_DIR}/src/qcbor_decode.c
    ${QCBOR_DIR}/src/qcbor_err_to_str.c
    ${QCBOR_DIR}/src/ieee754.c
)

target_compile_definitions(fdrp2040 PRIVATE
    FDRP2040_USB_VID=${FDRP2040_USB_VID}
    FDRP2040_USB_PID=${FDRP2040_USB_PID}
    FDRP2040_UP_GPIO=${FDRP2040_UP_GPIO}
    uECC_PLATFORM=4
    uECC_OPTIMIZATION_LEVEL=2
    uECC_SUPPORTS_secp160r1=0
    uECC_SUPPORTS_secp192r1=0
    uECC_SUPPORTS_secp224r1=0
    uECC_SUPPORTS_secp256r1=1
    uECC_SUPPORTS_secp256k1=0
    uECC_SUPPORT_COMPRESSED_POINT=0
    # QCBOR: caller-owned buffers only; no string allocator / malloc path.
    USEFULBUF_DISABLE_ALL_FLOAT
    QCBOR_DISABLE_PREFERRED_FLOAT
    QCBOR_DISABLE_FLOAT_HW_USE
    QCBOR_DISABLE_INDEFINITE_LENGTH_STRINGS
)

target_include_directories(fdrp2040 PRIVATE
    ${FDRP2040_SRC_DIR}
    ${FDRP2040_SRC_DIR}/usb
    ${FDRP2040_SRC_DIR}/crypto
    ${MICRO_ECC_DIR}
    ${QCBOR_DIR}/inc
    ${QCBOR_DIR}/src
)

target_link_libraries(fdrp2040
    pico_stdlib
    pico_unique_id
    pico_rand
    hardware_flash
    pico_mbedtls
    tinyusb_device
)

pico_enable_stdio_usb(fdrp2040 0)
pico_enable_stdio_uart(fdrp2040 0)

pico_add_extra_outputs(fdrp2040)
