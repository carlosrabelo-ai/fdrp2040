#include "ctap2/ctap2_reset.h"

#include "board/user_presence.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "ctaphid/ctaphid.h"

#define RESET_WINDOW_MS 10000u

static int reply_status(uint8_t *resp, size_t *resp_len, uint8_t status)
{
    if (*resp_len < 1) {
        return -1;
    }
    resp[0] = status;
    *resp_len = 1;
    return 0;
}

int ctap2_reset(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len)
{
    uint32_t now = up_millis_since_boot();
    uint32_t remaining;
    bool present;

    (void)params;
    (void)params_len;

    if (now > RESET_WINDOW_MS) {
        return reply_status(resp, resp_len, CTAP2_ERR_NOT_ALLOWED);
    }
    remaining = RESET_WINDOW_MS - now;
    if (remaining == 0u) {
        present = up_button_is_pressed();
    } else {
        ctaphid_keepalive_arm(CTAPHID_KEEPALIVE_STATUS_UPNEEDED);
        present = up_wait_for_present(remaining);
        ctaphid_keepalive_disarm();
    }
    if (!present) {
        return reply_status(resp, resp_len, CTAP2_ERR_NOT_ALLOWED);
    }

    if (provision_reset() != PROVISION_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (clientpin_init() != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    return reply_status(resp, resp_len, CTAP2_OK);
}
