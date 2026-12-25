#include "ctap2/ctap2.h"

#include "ctap2/cbor_helpers.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2_get_assertion.h"
#include "ctap2/ctap2_make_credential.h"
#include "ctap2/ctap2_reset.h"
#include "ctap2/provision.h"
#include "ctaphid/ctaphid.h"

#include <stdbool.h>

static int reply_status(uint8_t *resp, size_t *resp_len, uint8_t status)
{
    if (*resp_len < 1) {
        return -1;
    }
    resp[0] = status;
    *resp_len = 1;
    return 0;
}

static int handle_get_info(uint8_t *resp, size_t *resp_len)
{
    uint8_t aaguid[PROVISION_AAGUID_LEN];
    cbor_encoder_t enc;
    size_t cbor_len = 0;
    size_t cap;

    if (*resp_len < 2) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    if (provision_get_aaguid(aaguid) != PROVISION_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    cap = *resp_len - 1u;
    if (cbor_encoder_init(&enc, resp + 1, cap) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    cbor_encoder_open_map(&enc);

    cbor_encoder_open_array_in_map(&enc, 0x01);
    cbor_encoder_add_text(&enc, "FIDO_2_0");
    cbor_encoder_close_array(&enc);

    cbor_encoder_add_bytes_to_map(&enc, 0x03, aaguid, sizeof(aaguid));

    cbor_encoder_open_map_in_map(&enc, 0x04);
    cbor_encoder_add_bool_to_map_sz(&enc, "rk", true);
    cbor_encoder_add_bool_to_map_sz(&enc, "up", true);
    cbor_encoder_add_bool_to_map_sz(&enc, "clientPin", clientpin_is_pin_set() != 0);
    cbor_encoder_close_map(&enc);

    cbor_encoder_add_uint_to_map(&enc, 0x05, CTAPHID_MAX_MESSAGE);

    cbor_encoder_open_array_in_map(&enc, 0x06);
    cbor_encoder_add_uint(&enc, 1);
    cbor_encoder_close_array(&enc);

    cbor_encoder_close_map(&enc);

    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    resp[0] = CTAP2_OK;
    *resp_len = 1u + cbor_len;
    return 0;
}

int ctap2_handle_cbor(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len)
{
    uint8_t cmd;

    if (resp == NULL || resp_len == NULL || *resp_len == 0) {
        return -1;
    }
    if (req == NULL || req_len == 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    cmd = req[0];
    if (cmd != CTAP2_CMD_GET_NEXT_ASSERTION) {
        ctap2_get_assertion_clear_cursor();
    }
    switch (cmd) {
    case CTAP2_CMD_MAKE_CREDENTIAL:
        return ctap2_make_credential(req + 1, req_len - 1u, resp, resp_len);
    case CTAP2_CMD_GET_ASSERTION:
        return ctap2_get_assertion(req + 1, req_len - 1u, resp, resp_len);
    case CTAP2_CMD_GET_NEXT_ASSERTION:
        return ctap2_get_next_assertion(req + 1, req_len - 1u, resp, resp_len);
    case CTAP2_CMD_GET_INFO:
        return handle_get_info(resp, resp_len);
    case CTAP2_CMD_CLIENT_PIN:
        return clientpin_handle(req + 1, req_len - 1u, resp, resp_len);
    case CTAP2_CMD_RESET:
        return ctap2_reset(req + 1, req_len - 1u, resp, resp_len);
    default:
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
}
