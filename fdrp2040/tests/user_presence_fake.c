#include "board/user_presence.h"

#include <stddef.h>

static up_poll_fn s_poll;
static int s_present = 1;
static uint32_t s_now_ms;

void up_fake_set_millis(uint32_t ms)
{
    s_now_ms = ms;
}

void up_fake_set_present(int present)
{
    s_present = present;
}

void up_init(void)
{
    s_present = 1;
}

void up_set_poll_function(up_poll_fn fn)
{
    s_poll = fn;
}

bool up_button_is_pressed(void)
{
    return s_present != 0;
}

bool up_wait_for_present(uint32_t timeout_ms)
{
    (void)timeout_ms;
    if (s_poll != NULL) {
        s_poll();
    }
    return s_present != 0;
}

void up_wink(uint32_t duration_ms)
{
    (void)duration_ms;
}

uint32_t up_millis_since_boot(void)
{
    return s_now_ms;
}
