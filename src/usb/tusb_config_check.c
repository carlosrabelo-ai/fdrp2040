/*
 * Compile the production TinyUSB config into the firmware without linking the
 * device stack yet (descriptors and tud_task arrive in later tasks).
 */
#define OPT_MCU_RP2040           1100
#define OPT_OS_NONE              1
#define OPT_MODE_DEFAULT_SPEED   0x0000
#define CFG_TUSB_MCU             OPT_MCU_RP2040

#include "tusb_config.h"

#if CFG_TUD_ENABLED != 1
#error "CFG_TUD_ENABLED must be 1"
#endif
#if BOARD_TUD_RHPORT != 0
#error "BOARD_TUD_RHPORT must be 0"
#endif
#if CFG_TUD_HID != 1
#error "CFG_TUD_HID must be 1"
#endif
#if CFG_TUD_CDC != 0
#error "CFG_TUD_CDC must be 0 in production"
#endif
#if CFG_TUD_MSC != 0
#error "CFG_TUD_MSC must be 0 in production"
#endif
#if CFG_TUD_HID_EP_BUFSIZE < 64
#error "CFG_TUD_HID_EP_BUFSIZE must fit 64-byte reports"
#endif

/* Keep the translation unit live so the config is part of the link. */
const int fdrp2040_tusb_hid_only =
    (CFG_TUD_HID == 1) && (CFG_TUD_CDC == 0) && (CFG_TUD_MSC == 0);
