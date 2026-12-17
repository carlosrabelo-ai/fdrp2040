#include "catch.hpp"
#include "ctap2/cbor_helpers.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "crypto/crypto_hal.h"
#include "ctaphid/ctaphid.h"
#include "flash/flash_kv.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

void encode_platform_cose(cbor_encoder_t *enc, int64_t label, const uint8_t pub[64])
{
    cbor_encoder_open_map_in_map(enc, label);
    cbor_encoder_add_int_to_map(enc, 1, 2);
    cbor_encoder_add_int_to_map(enc, 3, -25);
    cbor_encoder_add_int_to_map(enc, -1, 1);
    cbor_encoder_add_bytes_to_map(enc, -2, pub, 32);
    cbor_encoder_add_bytes_to_map(enc, -3, pub + 32, 32);
    cbor_encoder_close_map(enc);
}

std::vector<uint8_t> build_set_pin_request(const uint8_t platform_pub[64],
                                           const uint8_t new_pin_enc[64],
                                           const uint8_t pin_uv_auth[16])
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 0x01, CLIENTPIN_PROTOCOL_1);
    cbor_encoder_add_uint_to_map(&enc, 0x02, CLIENTPIN_SUB_SET_PIN);
    encode_platform_cose(&enc, 0x03, platform_pub);
    cbor_encoder_add_bytes_to_map(&enc, 0x04, pin_uv_auth, 16);
    cbor_encoder_add_bytes_to_map(&enc, 0x05, new_pin_enc, 64);
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_CLIENT_PIN);
    req.insert(req.end(), params, params + params_len);
    return req;
}

bool getinfo_clientpin_option(void)
{
    const uint8_t req[] = {CTAP2_CMD_GET_INFO};
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req, sizeof(req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);

    cbor_decoder_t dec;
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map_in_map(&dec, 0x04) == CBOR_HELPER_OK);
    bool client_pin = false;
    REQUIRE(cbor_decoder_get_bool_in_map_sz(&dec, "clientPin", &client_pin) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return client_pin;
}

} // namespace

TEST_CASE("clientpin setPIN persists and GetInfo clientPin becomes true", "[clientpin]")
{
    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(clientpin_init() == CLIENTPIN_OK);
    REQUIRE(clientpin_is_pin_set() == 0);
    REQUIRE_FALSE(getinfo_clientpin_option());

    uint8_t auth_pub[64];
    REQUIRE(clientpin_get_agreement_public(auth_pub) == CLIENTPIN_OK);

    uint8_t platform_priv[32];
    uint8_t platform_pub[64];
    REQUIRE(crypto_p256_keypair(platform_priv, platform_pub) == 0);

    /* Shared secret from platform side (same KDF as authenticator). */
    uint8_t ecdh_xy[64];
    uint8_t shared[32];
    REQUIRE(crypto_ecdh_p256(platform_priv, auth_pub, ecdh_xy) == 0);
    REQUIRE(crypto_sha256(ecdh_xy, 32, shared) == 0);

    const char *pin = "2468";
    uint8_t padded[64];
    std::memset(padded, 0, sizeof(padded));
    std::memcpy(padded, pin, std::strlen(pin));

    uint8_t iv[16] = {0};
    uint8_t new_pin_enc[64];
    REQUIRE(crypto_aes256_cbc_encrypt(shared, iv, padded, sizeof(padded), new_pin_enc) == 0);

    uint8_t mac[32];
    REQUIRE(crypto_hmac_sha256(shared, 32, new_pin_enc, sizeof(new_pin_enc), mac) == 0);
    uint8_t pin_uv_auth[16];
    std::memcpy(pin_uv_auth, mac, 16);

    std::vector<uint8_t> req = build_set_pin_request(platform_pub, new_pin_enc, pin_uv_auth);
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp_len == 1);
    REQUIRE(resp[0] == CTAP2_OK);

    REQUIRE(clientpin_is_pin_set() == 1);
    REQUIRE(getinfo_clientpin_option());

    /* Second setPIN must fail. */
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_NOT_ALLOWED);
}
