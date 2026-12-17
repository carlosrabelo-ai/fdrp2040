#include "catch.hpp"
#include "ctap2/cbor_helpers.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "crypto/crypto_hal.h"
#include "ctaphid/ctaphid.h"
#include "flash/flash_kv.h"

#include <cstring>
#include <string>

TEST_CASE("test_cbor_getinfo_roundtrip", "[ctap2]")
{
    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);

    uint8_t expected_aaguid[PROVISION_AAGUID_LEN];
    REQUIRE(provision_get_aaguid(expected_aaguid) == PROVISION_OK);

    const uint8_t req[] = {CTAP2_CMD_GET_INFO};
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);

    REQUIRE(ctap2_handle_cbor(req, sizeof(req), resp, &resp_len) == 0);
    REQUIRE(resp_len > 1);
    REQUIRE(resp[0] == CTAP2_OK);

    cbor_decoder_t dec;
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);

    REQUIRE(cbor_decoder_enter_array_in_map(&dec, 0x01) == CBOR_HELPER_OK);
    const char *text = nullptr;
    size_t text_len = 0;
    REQUIRE(cbor_decoder_get_text(&dec, &text, &text_len) == CBOR_HELPER_OK);
    REQUIRE(std::string(text, text_len) == "FIDO_2_0");
    REQUIRE(cbor_decoder_get_text(&dec, &text, &text_len) == CBOR_HELPER_OK);
    REQUIRE(std::string(text, text_len) == "U2F_V2");
    REQUIRE(cbor_decoder_exit_array(&dec) == CBOR_HELPER_OK);

    const uint8_t *bytes = nullptr;
    size_t bytes_len = 0;
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, 0x03, &bytes, &bytes_len) == CBOR_HELPER_OK);
    REQUIRE(bytes_len == PROVISION_AAGUID_LEN);
    REQUIRE(std::memcmp(bytes, expected_aaguid, PROVISION_AAGUID_LEN) == 0);

    REQUIRE(cbor_decoder_enter_map_in_map(&dec, 0x04) == CBOR_HELPER_OK);
    bool rk = true;
    bool up = false;
    bool client_pin = true;
    REQUIRE(cbor_decoder_get_bool_in_map_sz(&dec, "rk", &rk) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bool_in_map_sz(&dec, "up", &up) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bool_in_map_sz(&dec, "clientPin", &client_pin) == CBOR_HELPER_OK);
    REQUIRE_FALSE(rk);
    REQUIRE(up);
    REQUIRE_FALSE(client_pin);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);

    uint64_t max_msg = 0;
    REQUIRE(cbor_decoder_get_uint_in_map(&dec, 0x05, &max_msg) == CBOR_HELPER_OK);
    REQUIRE(max_msg == CTAPHID_MAX_MESSAGE);

    REQUIRE(cbor_decoder_enter_array_in_map(&dec, 0x06) == CBOR_HELPER_OK);
    uint64_t proto = 0;
    REQUIRE(cbor_decoder_get_uint(&dec, &proto) == CBOR_HELPER_OK);
    REQUIRE(proto == 1);
    REQUIRE(cbor_decoder_exit_array(&dec) == CBOR_HELPER_OK);

    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
}
