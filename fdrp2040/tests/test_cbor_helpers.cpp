#include "catch.hpp"
#include "ctap2/cbor_helpers.h"
#include "ctaphid/ctaphid.h"

#include <cstring>
#include <string>

TEST_CASE("cbor helpers encode and decode a CTAP2-style map", "[cbor]")
{
    uint8_t buf[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t encoded_len = 0;

    const uint8_t aaguid[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                                0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};

    REQUIRE(cbor_encoder_init(&enc, buf, sizeof(buf)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);

    cbor_encoder_open_array_in_map(&enc, 1);
    cbor_encoder_add_text(&enc, "FIDO_2_0");
    cbor_encoder_add_text(&enc, "U2F_V2");
    cbor_encoder_close_array(&enc);

    cbor_encoder_add_bytes_to_map(&enc, 3, aaguid, sizeof(aaguid));

    cbor_encoder_open_map_in_map(&enc, 4);
    cbor_encoder_add_bool_to_map_sz(&enc, "rk", false);
    cbor_encoder_add_bool_to_map_sz(&enc, "up", true);
    cbor_encoder_add_bool_to_map_sz(&enc, "clientPin", false);
    cbor_encoder_close_map(&enc);

    cbor_encoder_add_uint_to_map(&enc, 5, 1200);

    cbor_encoder_open_array_in_map(&enc, 6);
    cbor_encoder_add_uint(&enc, 1);
    cbor_encoder_close_array(&enc);

    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &encoded_len) == CBOR_HELPER_OK);
    REQUIRE(encoded_len > 0);
    REQUIRE(encoded_len <= CTAPHID_MAX_MESSAGE);

    cbor_decoder_t dec;
    REQUIRE(cbor_decoder_init(&dec, buf, encoded_len) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);

    REQUIRE(cbor_decoder_enter_array_in_map(&dec, 1) == CBOR_HELPER_OK);
    const char *text = nullptr;
    size_t text_len = 0;
    REQUIRE(cbor_decoder_get_text(&dec, &text, &text_len) == CBOR_HELPER_OK);
    REQUIRE(std::string(text, text_len) == "FIDO_2_0");
    REQUIRE(cbor_decoder_get_text(&dec, &text, &text_len) == CBOR_HELPER_OK);
    REQUIRE(std::string(text, text_len) == "U2F_V2");
    REQUIRE(cbor_decoder_exit_array(&dec) == CBOR_HELPER_OK);

    const uint8_t *bytes = nullptr;
    size_t bytes_len = 0;
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, 3, &bytes, &bytes_len) == CBOR_HELPER_OK);
    REQUIRE(bytes_len == sizeof(aaguid));
    REQUIRE(std::memcmp(bytes, aaguid, sizeof(aaguid)) == 0);

    REQUIRE(cbor_decoder_enter_map_in_map(&dec, 4) == CBOR_HELPER_OK);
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
    REQUIRE(cbor_decoder_get_uint_in_map(&dec, 5, &max_msg) == CBOR_HELPER_OK);
    REQUIRE(max_msg == 1200);

    REQUIRE(cbor_decoder_enter_array_in_map(&dec, 6) == CBOR_HELPER_OK);
    uint64_t proto = 0;
    REQUIRE(cbor_decoder_get_uint(&dec, &proto) == CBOR_HELPER_OK);
    REQUIRE(proto == 1);
    REQUIRE(cbor_decoder_exit_array(&dec) == CBOR_HELPER_OK);

    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
}

TEST_CASE("cbor helpers reject encode into an empty buffer", "[cbor]")
{
    uint8_t tiny[1];
    cbor_encoder_t enc;
    size_t encoded_len = 0;

    REQUIRE(cbor_encoder_init(&enc, tiny, sizeof(tiny)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 5, 1200);
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &encoded_len) == CBOR_HELPER_ERR);
}
