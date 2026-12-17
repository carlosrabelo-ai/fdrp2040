#include "catch.hpp"
#include "ctap2/cbor_helpers.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2.h"
#include "crypto/crypto_hal.h"
#include "ctaphid/ctaphid.h"

#include <cstring>
#include <vector>

namespace {

std::vector<uint8_t> build_get_key_agreement_request()
{
    uint8_t params[64];
    cbor_encoder_t enc;
    size_t params_len = 0;

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 0x01, CLIENTPIN_PROTOCOL_1);
    cbor_encoder_add_uint_to_map(&enc, 0x02, CLIENTPIN_SUB_GET_KEY_AGREEMENT);
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_CLIENT_PIN);
    req.insert(req.end(), params, params + params_len);
    return req;
}

} // namespace

TEST_CASE("clientpin getKeyAgreement COSE_Key format", "[clientpin]")
{
    crypto_init();
    REQUIRE(clientpin_init() == CLIENTPIN_OK);

    uint8_t expected_pub[64];
    REQUIRE(clientpin_get_agreement_public(expected_pub) == CLIENTPIN_OK);

    std::vector<uint8_t> req = build_get_key_agreement_request();
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);

    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp_len > 1);
    REQUIRE(resp[0] == CTAP2_OK);

    cbor_decoder_t dec;
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map_in_map(&dec, 0x01) == CBOR_HELPER_OK);

    uint64_t kty = 0;
    uint64_t crv = 0;
    /* Spiffy decode uses signed ints for COSE labels; helpers expose uint paths —
       read via get_uint for positive labels and decode bytes for x/y. */
    REQUIRE(cbor_decoder_get_uint_in_map(&dec, 1, &kty) == CBOR_HELPER_OK);
    REQUIRE(kty == 2);

    const uint8_t *x = nullptr;
    const uint8_t *y = nullptr;
    size_t x_len = 0;
    size_t y_len = 0;
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, -2, &x, &x_len) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, -3, &y, &y_len) == CBOR_HELPER_OK);
    REQUIRE(x_len == 32);
    REQUIRE(y_len == 32);
    REQUIRE(std::memcmp(x, expected_pub, 32) == 0);
    REQUIRE(std::memcmp(y, expected_pub + 32, 32) == 0);

    REQUIRE(cbor_decoder_get_uint_in_map(&dec, -1, &crv) == CBOR_HELPER_OK);
    REQUIRE(crv == 1);

    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
}
