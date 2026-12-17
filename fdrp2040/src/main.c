#include "board/user_presence.h"
#include "ctap2/clientpin.h"
#include "ctap2/provision.h"
#include "ctaphid/ctaphid.h"
#include "crypto/crypto_hal.h"
#include "flash/flash_kv.h"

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
    return up_millis_since_boot();
}

static void ctaphid_wink_bridge(void)
{
    up_wink(250);
}

static void led_fail_blink_forever(void)
{
    for (;;) {
        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        sleep_ms(500);
        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        sleep_ms(500);
    }
}

static void led_pass_double_blink(void)
{
    for (int i = 0; i < 2; i++) {
        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        sleep_ms(100);
        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        sleep_ms(100);
    }
}

/* Flash + RNG boot self-test (Milestone 2). */
static void boot_self_test(void)
{
    flash_kv_init();

    uint8_t nonce_bytes[4];
    if (crypto_random(nonce_bytes, sizeof(nonce_bytes)) != 0) {
        led_fail_blink_forever();
    }

    if (flash_kv_set("selftest", nonce_bytes, sizeof(nonce_bytes)) != FLASH_KV_OK) {
        led_fail_blink_forever();
    }

    uint8_t got[4];
    size_t got_len = sizeof(got);
    if (flash_kv_get("selftest", got, &got_len) != FLASH_KV_OK || got_len != sizeof(got) ||
        memcmp(got, nonce_bytes, sizeof(got)) != 0) {
        led_fail_blink_forever();
    }

    (void)flash_kv_delete("selftest");
    led_pass_double_blink();
}

static void boot_provision(void)
{
    if (provision_ensure() != PROVISION_OK) {
        led_fail_blink_forever();
    }
}

static void up_usb_poll(void)
{
    tud_task();
    ctaphid_usb_flush();
    ctaphid_task();
}

int main(void)
{
    up_init();
    crypto_init();
    boot_self_test();
    boot_provision();
    if (clientpin_init() != CLIENTPIN_OK) {
        led_fail_blink_forever();
    }

    /* Production path: HID-only TinyUSB device (no CDC stdio). */
    tusb_rhport_init_t const dev_init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_AUTO,
    };
    tusb_init(BOARD_TUD_RHPORT, &dev_init);

    ctaphid_init();
    ctaphid_set_send_function(ctaphid_usb_send);
    ctaphid_set_millis_function(pico_millis);
    ctaphid_set_wink_function(ctaphid_wink_bridge);
    up_set_poll_function(up_usb_poll);

    for (;;) {
        up_usb_poll();
        (void)up_button_is_pressed(); /* advance debounce while idle */
    }
}
