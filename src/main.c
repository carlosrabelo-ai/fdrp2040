#include "pico/stdlib.h"
#include "tusb.h"

int main(void)
{
    /* Production path: HID-only TinyUSB device (no CDC stdio). */
    tusb_rhport_init_t const dev_init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_AUTO,
    };
    tusb_init(BOARD_TUD_RHPORT, &dev_init);

    for (;;) {
        tud_task();
    }
}
