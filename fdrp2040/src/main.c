#include "ctaphid/ctaphid.h"

#include <string.h>

#include "pico/stdlib.h"
#include "tusb.h"

#define CTAPHID_TX_QUEUE_DEPTH 24

static uint8_t s_tx_q[CTAPHID_TX_QUEUE_DEPTH][CTAPHID_PACKET_SIZE];
static unsigned s_tx_head;
static unsigned s_tx_tail;
static unsigned s_tx_count;

static void ctaphid_usb_flush(void)
{
    if (s_tx_count == 0 || !tud_hid_ready()) {
        return;
    }
    tud_hid_report(0, s_tx_q[s_tx_head], CTAPHID_PACKET_SIZE);
    s_tx_head = (s_tx_head + 1u) % CTAPHID_TX_QUEUE_DEPTH;
    s_tx_count--;
}

static void ctaphid_usb_send(const uint8_t report[CTAPHID_PACKET_SIZE])
{
    if (s_tx_count >= CTAPHID_TX_QUEUE_DEPTH) {
        return;
    }
    memcpy(s_tx_q[s_tx_tail], report, CTAPHID_PACKET_SIZE);
    s_tx_tail = (s_tx_tail + 1u) % CTAPHID_TX_QUEUE_DEPTH;
    s_tx_count++;
    ctaphid_usb_flush();
}

void tud_hid_report_complete_cb(uint8_t instance, uint8_t const *report, uint16_t len)
{
    (void)instance;
    (void)report;
    (void)len;
    ctaphid_usb_flush();
}

static uint32_t pico_millis(void)
{
    return to_ms_since_boot(get_absolute_time());
}

/* Stub until board/user_presence provides up_wink. */
static void board_wink_stub(void)
{
    static int led_on;
    led_on = !led_on;
    gpio_put(PICO_DEFAULT_LED_PIN, led_on ? 1 : 0);
}

int main(void)
{
    /* Production path: HID-only TinyUSB device (no CDC stdio). */
    tusb_rhport_init_t const dev_init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_AUTO,
    };
    tusb_init(BOARD_TUD_RHPORT, &dev_init);

    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_LED_PIN, 0);

    ctaphid_init();
    ctaphid_set_send_function(ctaphid_usb_send);
    ctaphid_set_millis_function(pico_millis);
    ctaphid_set_wink_function(board_wink_stub);

    for (;;) {
        tud_task();
        ctaphid_usb_flush();
        ctaphid_task();
    }
}
