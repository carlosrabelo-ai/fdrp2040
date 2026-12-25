#include "catch.hpp"
#include "cred/credential.h"
#include "ctap2/cbor_helpers.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "crypto/crypto_hal.h"
#include "ctaphid/ctaphid.h"
#include "flash/flash_kv.h"

#include <cstring>
#include <vector>

namespace {

struct platform_keys_t {
    uint8_t priv[32];
    uint8_t pub[64];
    uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN];
};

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

void init_platform(platform_keys_t *keys)
{
    uint8_t auth_pub[64];
    uint8_t ecdh_xy[64];

    REQUIRE(clientpin_get_agreement_public(auth_pub) == CLIENTPIN_OK);
    REQUIRE(crypto_p256_keypair(keys->priv, keys->pub) == 0);
    REQUIRE(crypto_ecdh_p256(keys->priv, auth_pub, ecdh_xy) == 0);
    REQUIRE(crypto_sha256(ecdh_xy, 32, keys->shared) == 0);
}

void encrypt_pin(const uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN], const char *pin,
                 uint8_t out[64])
{
    uint8_t padded[64];
    uint8_t iv[16] = {0};
    size_t pin_len = std::strlen(pin);

    std::memset(padded, 0, sizeof(padded));
    std::memcpy(padded, pin, pin_len);
    REQUIRE(crypto_aes256_cbc_encrypt(shared, iv, padded, sizeof(padded), out) == 0);
}

void encrypt_pin_hash(const uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN], const char *pin,
                      uint8_t out[CLIENTPIN_PIN_HASH_LEN])
{
    uint8_t digest[32];
    uint8_t iv[16] = {0};

    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(pin), std::strlen(pin), digest) == 0);
    REQUIRE(crypto_aes256_cbc_encrypt(shared, iv, digest, CLIENTPIN_PIN_HASH_LEN, out) == 0);
}

void pin_token_setup(const platform_keys_t *keys)
{
    uint8_t new_pin_enc[64];
    uint8_t mac[32];
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;

    encrypt_pin(keys->shared, "2468", new_pin_enc);
    REQUIRE(crypto_hmac_sha256(keys->shared, CLIENTPIN_SHARED_SECRET_LEN, new_pin_enc,
                               sizeof(new_pin_enc), mac) == 0);

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 0x01, CLIENTPIN_PROTOCOL_1);
    cbor_encoder_add_uint_to_map(&enc, 0x02, CLIENTPIN_SUB_SET_PIN);
    encode_platform_cose(&enc, 0x03, keys->pub);
    cbor_encoder_add_bytes_to_map(&enc, 0x04, mac, 16);
    cbor_encoder_add_bytes_to_map(&enc, 0x05, new_pin_enc, sizeof(new_pin_enc));
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_CLIENT_PIN);
    req.insert(req.end(), params, params + params_len);
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);
}

std::vector<uint8_t> get_pin_token(const platform_keys_t *keys)
{
    uint8_t pin_hash_enc[CLIENTPIN_PIN_HASH_LEN];
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;

    encrypt_pin_hash(keys->shared, "2468", pin_hash_enc);
    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 0x01, CLIENTPIN_PROTOCOL_1);
    cbor_encoder_add_uint_to_map(&enc, 0x02, CLIENTPIN_SUB_GET_PIN_TOKEN);
    encode_platform_cose(&enc, 0x03, keys->pub);
    cbor_encoder_add_bytes_to_map(&enc, 0x06, pin_hash_enc, sizeof(pin_hash_enc));
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_CLIENT_PIN);
    req.insert(req.end(), params, params + params_len);

    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);

    cbor_decoder_t dec;
    const uint8_t *bytes = nullptr;
    size_t bytes_len = 0;
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, 0x02, &bytes, &bytes_len) == CBOR_HELPER_OK);
    REQUIRE(bytes_len == 32);

    std::vector<uint8_t> token(32);
    uint8_t iv[16] = {0};
    REQUIRE(crypto_aes256_cbc_decrypt(keys->shared, iv, bytes, bytes_len, token.data()) == 0);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return token;
}

std::vector<uint8_t> make_pin_uv_auth_param(const std::vector<uint8_t> &token,
                                            const uint8_t cdh[32])
{
    uint8_t mac[32];

    REQUIRE(crypto_hmac_sha256(token.data(), token.size(), cdh, 32, mac) == 0);
    return std::vector<uint8_t>(mac, mac + 16);
}

std::vector<uint8_t> build_make_credential_request(const uint8_t cdh[32],
                                                   const std::vector<uint8_t> *pin_param,
                                                   uint64_t pin_protocol)
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;
    const uint8_t user_id[4] = {0x01, 0x02, 0x03, 0x04};

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);

    cbor_encoder_add_bytes_to_map(&enc, 0x01, cdh, 32);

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
    cbor_encoder_add_bool_to_map_sz(&enc, "rk", false);
    cbor_encoder_close_map(&enc);

    if (pin_param != nullptr) {
        cbor_encoder_add_bytes_to_map(&enc, 0x08, pin_param->data(), pin_param->size());
        cbor_encoder_add_uint_to_map(&enc, 0x09, pin_protocol);
    }

    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_MAKE_CREDENTIAL);
    req.insert(req.end(), params, params + params_len);
    return req;
}

std::vector<uint8_t> build_get_assertion_request(const uint8_t cdh[32],
                                                 const std::vector<uint8_t> &cred_id,
                                                 const std::vector<uint8_t> *pin_param,
                                                 uint64_t pin_protocol)
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;

    REQUIRE(cred_id.size() == CRED_ID_LEN);
    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);

    cbor_encoder_add_text_to_map(&enc, 0x01, "example.com");
    cbor_encoder_add_bytes_to_map(&enc, 0x02, cdh, 32);

    cbor_encoder_open_array_in_map(&enc, 0x03);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_text_to_map_sz(&enc, "type", "public-key");
    cbor_encoder_add_bytes_to_map_sz(&enc, "id", cred_id.data(), cred_id.size());
    cbor_encoder_close_map(&enc);
    cbor_encoder_close_array(&enc);

    if (pin_param != nullptr) {
        cbor_encoder_add_bytes_to_map(&enc, 0x06, pin_param->data(), pin_param->size());
        cbor_encoder_add_uint_to_map(&enc, 0x07, pin_protocol);
    }

    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_GET_ASSERTION);
    req.insert(req.end(), params, params + params_len);
    return req;
}

std::vector<uint8_t> extract_auth_data(const uint8_t *resp, size_t resp_len)
{
    cbor_decoder_t dec;
    const uint8_t *bytes = nullptr;
    size_t bytes_len = 0;

    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, 0x02, &bytes, &bytes_len) == CBOR_HELPER_OK);
    std::vector<uint8_t> auth_data(bytes, bytes + bytes_len);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return auth_data;
}

} // namespace

TEST_CASE("test_pin_uv_auth_enforcement", "[ctap2][clientpin]")
{
    platform_keys_t keys;
    uint8_t cdh[32];
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len;

    for (size_t i = 0; i < sizeof(cdh); i++) {
        cdh[i] = static_cast<uint8_t>(0x10 + i);
    }

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(clientpin_init() == CLIENTPIN_OK);
    init_platform(&keys);
    pin_token_setup(&keys);

    std::vector<uint8_t> token = get_pin_token(&keys);
    std::vector<uint8_t> good_param = make_pin_uv_auth_param(token, cdh);
    std::vector<uint8_t> bad_param = good_param;
    bad_param[0] ^= 0x01;

    std::vector<uint8_t> req = build_make_credential_request(cdh, nullptr, 0);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_REQUIRED);

    req = build_make_credential_request(cdh, &bad_param, CLIENTPIN_PROTOCOL_1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_AUTH_INVALID);

    req = build_make_credential_request(cdh, &good_param, 2);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_AUTH_INVALID);

    req = build_make_credential_request(cdh, &good_param, CLIENTPIN_PROTOCOL_1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);

    std::vector<uint8_t> auth_data = extract_auth_data(resp, resp_len);
    REQUIRE(auth_data.size() >= 55 + CRED_ID_LEN);
    REQUIRE(auth_data[32] == (0x01 | 0x04 | 0x40));
    REQUIRE(((auth_data[53] << 8) | auth_data[54]) == CRED_ID_LEN);
    std::vector<uint8_t> cred_id(auth_data.begin() + 55, auth_data.begin() + 55 + CRED_ID_LEN);

    req = build_get_assertion_request(cdh, cred_id, nullptr, 0);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_REQUIRED);

    req = build_get_assertion_request(cdh, cred_id, &bad_param, CLIENTPIN_PROTOCOL_1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_AUTH_INVALID);

    req = build_get_assertion_request(cdh, cred_id, &good_param, CLIENTPIN_PROTOCOL_1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);

    auth_data = extract_auth_data(resp, resp_len);
    REQUIRE(auth_data.size() == 37);
    REQUIRE(auth_data[32] == (0x01 | 0x04));
}
