#include "catch.hpp"
#include "ctap2/cbor_helpers.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "crypto/crypto_hal.h"
#include "ctaphid/ctaphid.h"
#include "flash/flash_kv.h"

#include <cstring>
#include <vector>

namespace {

std::vector<uint8_t> build_make_credential_request(bool rk)
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;
    const uint8_t cdh[32] = {0};
    const uint8_t user_id[4] = {0x01, 0x02, 0x03, 0x04};

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);

    cbor_encoder_add_bytes_to_map(&enc, 0x01, cdh, sizeof(cdh));

    cbor_encoder_open_map_in_map(&enc, 0x02);
    cbor_encoder_add_text_to_map_sz(&enc, "id", "example.com");
    cbor_encoder_add_text_to_map_sz(&enc, "name", "Example");
    cbor_encoder_close_map(&enc);

    cbor_encoder_open_map_in_map(&enc, 0x03);
    cbor_encoder_add_bytes_to_map_sz(&enc, "id", user_id, sizeof(user_id));
    cbor_encoder_add_text_to_map_sz(&enc, "name", "user");
    cbor_encoder_close_map(&enc);

    cbor_encoder_open_array_in_map(&enc, 0x04);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_text_to_map_sz(&enc, "type", "public-key");
    cbor_encoder_add_int_to_map_sz(&enc, "alg", -7);
    cbor_encoder_close_map(&enc);
    cbor_encoder_close_array(&enc);

    cbor_encoder_open_map_in_map(&enc, 0x07);
    cbor_encoder_add_bool_to_map_sz(&enc, "rk", rk);
    cbor_encoder_close_map(&enc);

    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_MAKE_CREDENTIAL);
    req.insert(req.end(), params, params + params_len);
    return req;
}

} // namespace

TEST_CASE("test_make_credential_reject_rk", "[ctap2]")
{
    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);

    std::vector<uint8_t> req = build_make_credential_request(true);
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);

    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp_len == 1);
    REQUIRE(resp[0] == CTAP2_ERR_UNSUPPORTED_OPTION);
}
