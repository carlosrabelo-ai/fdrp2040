#include "usb_descriptors.h"

#include <string.h>

#include "ctaphid/ctaphid.h"
#include "pico/unique_id.h"
#include "tusb.h"

enum {
    ITF_NUM_HID = 0,
    ITF_NUM_TOTAL
};

enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
};

#define EPNUM_HID_OUT 0x01
#define EPNUM_HID_IN  0x81

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN)

/* FIDO Alliance Usage Page 0xF1D0, Usage 0x01, 64-byte IN/OUT reports. */
static uint8_t const desc_hid_report[] = {
    0x06, 0xD0, 0xF1, /* Usage Page (FIDO Alliance) */
    0x09, 0x01,       /* Usage (U2F Authenticator Device) */
    0xA1, 0x01,       /* Collection (Application) */
    0x09, 0x20,       /*   Usage (Input Report Data) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x40,       /*   Report Count (64) */
    0x81, 0x02,       /*   Input (Data, Var, Abs) */
    0x09, 0x21,       /*   Usage (Output Report Data) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x40,       /*   Report Count (64) */
    0x91, 0x02,       /*   Output (Data, Var, Abs) */
    0xC0              /* End Collection */
};

static tusb_desc_device_t const desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = (uint16_t)FDRP2040_USB_VID,
    .idProduct = (uint16_t)FDRP2040_USB_PID,
    .bcdDevice = 0x0100,
    .iManufacturer = STRID_MANUFACTURER,
    .iProduct = STRID_PRODUCT,
    .iSerialNumber = STRID_SERIAL,
    .bNumConfigurations = 0x01
};

static uint8_t const desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    TUD_HID_INOUT_DESCRIPTOR(
        ITF_NUM_HID,
        0,
        HID_ITF_PROTOCOL_NONE,
        sizeof(desc_hid_report),
        EPNUM_HID_OUT,
        EPNUM_HID_IN,
        CFG_TUD_HID_EP_BUFSIZE,
        5)
};

static char const *const string_desc_arr[] = {
    (const char[]){0x09, 0x04}, /* English (0x0409) */
    "fdrp2040",
    FDRP2040_USB_PRODUCT_STRING,
    NULL /* serial filled at runtime */
};

static char usb_serial[PICO_UNIQUE_BOARD_ID_SIZE_BYTES * 2 + 1];
static uint16_t desc_str[32 + 1];
static int serial_ready;

static void ensure_serial(void)
{
    if (serial_ready) {
        return;
    }
    pico_get_unique_board_id_string(usb_serial, sizeof(usb_serial));
    serial_ready = 1;
}

uint8_t const *tud_descriptor_device_cb(void)
{
    return (uint8_t const *)&desc_device;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return desc_configuration;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t itf)
{
    (void)itf;
    return desc_hid_report;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    size_t chr_count = 0;

    switch (index) {
    case STRID_LANGID:
        memcpy(&desc_str[1], string_desc_arr[0], 2);
        chr_count = 1;
        break;

    case STRID_SERIAL:
        ensure_serial();
        {
            size_t const max_count = (sizeof(desc_str) / sizeof(desc_str[0])) - 1;
            chr_count = strlen(usb_serial);
            if (chr_count > max_count) {
                chr_count = max_count;
            }
            for (size_t i = 0; i < chr_count; i++) {
                desc_str[1 + i] = (uint16_t)usb_serial[i];
            }
        }
        break;

    default:
        if (index >= (sizeof(string_desc_arr) / sizeof(string_desc_arr[0]))) {
            return NULL;
        }
        {
            char const *str = string_desc_arr[index];
            size_t const max_count = (sizeof(desc_str) / sizeof(desc_str[0])) - 1;
            chr_count = strlen(str);
            if (chr_count > max_count) {
                chr_count = max_count;
            }
            for (size_t i = 0; i < chr_count; i++) {
                desc_str[1 + i] = (uint16_t)str[i];
            }
        }
        break;
    }

    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return desc_str;
}

uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen)
{
    (void)itf;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)reqlen;
    return 0;
}

void tud_hid_set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize)
{
    (void)itf;
    (void)report_id;

    if (report_type != HID_REPORT_TYPE_OUTPUT || buffer == NULL) {
        return;
    }
    if (bufsize < CTAPHID_PACKET_SIZE) {
        return;
    }
    ctaphid_on_hid_report_out(buffer);
}
