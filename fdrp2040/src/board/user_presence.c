#include "board/user_presence.h"

#include "hardware/gpio.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define UP_DEBOUNCE_MS 20u

static int s_stable;
static int s_candidate;
static uint32_t s_candidate_since_ms;
static int s_debounce_inited;
static up_poll_fn s_poll;

uint32_t up_millis_since_boot(void)
{
    return to_ms_since_boot(get_absolute_time());
}

#if FDRP2040_UP_GPIO < 0
static bool __no_inline_not_in_flash_func(up_raw_bootsel_pressed)(void)
{
    const uint cs_pin_index = 1;
    uint32_t flags = save_and_disable_interrupts();

    hw_write_masked(&ioqspi_hw->io[cs_pin_index].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);

    for (volatile int i = 0; i < 1000; i++) {
    }

    /* BOOTSEL pulls QSPI CS low when pressed. */
    bool pressed = (sio_hw->gpio_hi_in & (1u << cs_pin_index)) == 0u;

    hw_write_masked(&ioqspi_hw->io[cs_pin_index].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);

    restore_interrupts(flags);
    return pressed;
}
#endif

static bool up_raw_pressed(void)
{
#if FDRP2040_UP_GPIO >= 0
    return gpio_get(FDRP2040_UP_GPIO) == 0; /* active low with pull-up */
#else
    return up_raw_bootsel_pressed();
#endif
}

void up_init(void)
{
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_LED_PIN, 0);

#if FDRP2040_UP_GPIO >= 0
    gpio_init(FDRP2040_UP_GPIO);
    gpio_set_dir(FDRP2040_UP_GPIO, GPIO_IN);
    gpio_pull_up(FDRP2040_UP_GPIO);
#endif

    s_stable = 0;
    s_candidate = 0;
    s_candidate_since_ms = up_millis_since_boot();
    s_debounce_inited = 1;
}

bool up_button_is_pressed(void)
{
    if (!s_debounce_inited) {
        up_init();
    }

    bool raw = up_raw_pressed();
    uint32_t now = up_millis_since_boot();

    if ((int)raw != s_candidate) {
        s_candidate = (int)raw;
        s_candidate_since_ms = now;
    } else if ((now - s_candidate_since_ms) >= UP_DEBOUNCE_MS) {
        s_stable = s_candidate;
    }

    return s_stable != 0;
}

void up_set_poll_function(up_poll_fn fn)
{
    s_poll = fn;
}

bool up_wait_for_present(uint32_t timeout_ms)
{
    uint32_t start = up_millis_since_boot();
    uint32_t last_toggle = start;
    int led_on = 0;

    for (;;) {
        if (up_button_is_pressed()) {
            gpio_put(PICO_DEFAULT_LED_PIN, 0);
            return true;
        }
        uint32_t now = up_millis_since_boot();
        if (timeout_ms != 0u && (now - start) >= timeout_ms) {
            gpio_put(PICO_DEFAULT_LED_PIN, 0);
            return false;
        }
        if ((now - last_toggle) >= 250u) {
            led_on = !led_on;
            gpio_put(PICO_DEFAULT_LED_PIN, led_on ? 1 : 0);
            last_toggle = now;
        }
        if (s_poll != NULL) {
            s_poll();
        }
        tight_loop_contents();
    }
}

void up_wink(uint32_t duration_ms)
{
    if (duration_ms == 0u) {
        duration_ms = 200u;
    }

    uint32_t start = up_millis_since_boot();
    while ((up_millis_since_boot() - start) < duration_ms) {
        gpio_put(PICO_DEFAULT_LED_PIN, 1);
        sleep_ms(40);
        gpio_put(PICO_DEFAULT_LED_PIN, 0);
        sleep_ms(40);
        if ((up_millis_since_boot() - start) >= duration_ms) {
            break;
        }
    }
    gpio_put(PICO_DEFAULT_LED_PIN, 0);
}
