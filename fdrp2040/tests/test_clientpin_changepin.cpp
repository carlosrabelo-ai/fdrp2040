#include "catch.hpp"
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

std::vector<uint8_t> build_request(uint8_t sub, const uint8_t *platform_pub,
                                   const uint8_t *pin_uv_auth, size_t pin_uv_auth_len,
                                   const uint8_t *new_pin_enc, size_t new_pin_enc_len,
                                   const uint8_t *pin_hash_enc, size_t pin_hash_enc_len)
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 0x01, CLIENTPIN_PROTOCOL_1);
    cbor_encoder_add_uint_to_map(&enc, 0x02, sub);
    if (platform_pub != nullptr) {
        encode_platform_cose(&enc, 0x03, platform_pub);
    }
    if (pin_uv_auth != nullptr) {
        cbor_encoder_add_bytes_to_map(&enc, 0x04, pin_uv_auth, pin_uv_auth_len);
    }
    if (new_pin_enc != nullptr) {
        cbor_encoder_add_bytes_to_map(&enc, 0x05, new_pin_enc, new_pin_enc_len);
    }
    if (pin_hash_enc != nullptr) {
        cbor_encoder_add_bytes_to_map(&enc, 0x06, pin_hash_enc, pin_hash_enc_len);
    }
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_CLIENT_PIN);
    req.insert(req.end(), params, params + params_len);
    return req;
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

    REQUIRE(pin_len >= 4);
    REQUIRE(pin_len <= 63);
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

void puv_auth(const uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN], const uint8_t *msg,
              size_t msg_len, uint8_t out[16])
{
    uint8_t mac[32];

    REQUIRE(crypto_hmac_sha256(shared, CLIENTPIN_SHARED_SECRET_LEN, msg, msg_len, mac) == 0);
    std::memcpy(out, mac, 16);
}

std::vector<uint8_t> set_pin_request(const platform_keys_t *keys, const char *pin)
{
    uint8_t new_pin_enc[64];
    uint8_t mac[16];

    encrypt_pin(keys->shared, pin, new_pin_enc);
    puv_auth(keys->shared, new_pin_enc, sizeof(new_pin_enc), mac);
    return build_request(CLIENTPIN_SUB_SET_PIN, keys->pub, mac, sizeof(mac), new_pin_enc,
                         sizeof(new_pin_enc), nullptr, 0);
}

std::vector<uint8_t> change_pin_request(const platform_keys_t *keys, const char *old_pin,
                                        const char *new_pin)
{
    uint8_t new_pin_enc[64];
    uint8_t pin_hash_enc[CLIENTPIN_PIN_HASH_LEN];
    uint8_t auth_msg[64 + CLIENTPIN_PIN_HASH_LEN];
    uint8_t mac[16];

    encrypt_pin(keys->shared, new_pin, new_pin_enc);
    encrypt_pin_hash(keys->shared, old_pin, pin_hash_enc);
    std::memcpy(auth_msg, new_pin_enc, sizeof(new_pin_enc));
    std::memcpy(auth_msg + sizeof(new_pin_enc), pin_hash_enc, sizeof(pin_hash_enc));
    puv_auth(keys->shared, auth_msg, sizeof(auth_msg), mac);

    return build_request(CLIENTPIN_SUB_CHANGE_PIN, keys->pub, mac, sizeof(mac), new_pin_enc,
                         sizeof(new_pin_enc), pin_hash_enc, sizeof(pin_hash_enc));
}

uint64_t decode_retries(const uint8_t *resp, size_t resp_len)
{
    cbor_decoder_t dec;
    uint64_t retries = 0;

    REQUIRE(resp_len > 1);
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_uint_in_map(&dec, 0x03, &retries) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return retries;
}

void submit(const std::vector<uint8_t> &req, uint8_t *resp, size_t *resp_len)
{
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, resp_len) == 0);
}

uint64_t get_retries_value(void)
{
    std::vector<uint8_t> req =
        build_request(CLIENTPIN_SUB_GET_RETRIES, nullptr, nullptr, 0, nullptr, 0, nullptr, 0);
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len = sizeof(resp);

    submit(req, resp, &resp_len);
    REQUIRE(resp[0] == CTAP2_OK);
    return decode_retries(resp, resp_len);
}

std::vector<uint8_t> get_pin_token_request(const platform_keys_t *keys, const char *pin)
{
    uint8_t pin_hash_enc[CLIENTPIN_PIN_HASH_LEN];

    encrypt_pin_hash(keys->shared, pin, pin_hash_enc);
    return build_request(CLIENTPIN_SUB_GET_PIN_TOKEN, keys->pub, nullptr, 0, nullptr, 0,
                         pin_hash_enc, sizeof(pin_hash_enc));
}

std::vector<uint8_t> decode_token(const uint8_t *resp, size_t resp_len)
{
    cbor_decoder_t dec;
    const uint8_t *bytes = nullptr;
    size_t bytes_len = 0;

    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(resp_len > 1);
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, 0x02, &bytes, &bytes_len) == CBOR_HELPER_OK);
    REQUIRE(bytes_len == 32);
    std::vector<uint8_t> enc(bytes, bytes + bytes_len);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return enc;
}

} // namespace

TEST_CASE("test_clientpin_retry_clamp", "[clientpin]")
{
    platform_keys_t keys;
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len;

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(clientpin_init() == CLIENTPIN_OK);
    init_platform(&keys);

    REQUIRE(get_retries_value() == 8);

    std::vector<uint8_t> req = set_pin_request(&keys, "2468");
    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    REQUIRE(resp_len == 1);
    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(get_retries_value() == 8);

    req = change_pin_request(&keys, "2468", "1357");
    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    REQUIRE(resp_len == 1);
    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(get_retries_value() == 8);

    for (int attempt = 1; attempt <= 8; attempt++) {
        req = change_pin_request(&keys, "2468", "9999");
        resp_len = sizeof(resp);
        submit(req, resp, &resp_len);

        if (attempt < 8) {
            REQUIRE(resp[0] == CTAP2_ERR_PIN_INVALID);
            REQUIRE(decode_retries(resp, resp_len) == static_cast<uint64_t>(8 - attempt));
        } else {
            REQUIRE(resp[0] == CTAP2_ERR_PIN_BLOCKED);
            REQUIRE(decode_retries(resp, resp_len) == 0);
        }
    }

    /* Blocked at 0 even with the correct current PIN until authenticatorReset. */
    req = change_pin_request(&keys, "1357", "8642");
    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_BLOCKED);
    REQUIRE(decode_retries(resp, resp_len) == 0);
    REQUIRE(get_retries_value() == 0);
}

TEST_CASE("test_clientpin_get_pin_token", "[clientpin]")
{
    platform_keys_t keys;
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len;

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(clientpin_init() == CLIENTPIN_OK);
    init_platform(&keys);

    std::vector<uint8_t> req = set_pin_request(&keys, "2468");
    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    REQUIRE(resp[0] == CTAP2_OK);

    uint8_t iv[16] = {0};
    uint8_t token1[32];
    uint8_t token2[32];

    req = get_pin_token_request(&keys, "2468");
    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    std::vector<uint8_t> enc1 = decode_token(resp, resp_len);
    REQUIRE(crypto_aes256_cbc_decrypt(keys.shared, iv, enc1.data(), enc1.size(), token1) == 0);

    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    std::vector<uint8_t> enc2 = decode_token(resp, resp_len);
    REQUIRE(crypto_aes256_cbc_decrypt(keys.shared, iv, enc2.data(), enc2.size(), token2) == 0);
    REQUIRE(std::memcmp(token1, token2, sizeof(token1)) != 0);

    req = get_pin_token_request(&keys, "0000");
    resp_len = sizeof(resp);
    submit(req, resp, &resp_len);
    REQUIRE(resp[0] == CTAP2_ERR_PIN_INVALID);
    REQUIRE(decode_retries(resp, resp_len) == 7);
    REQUIRE(get_retries_value() == 7);
}
