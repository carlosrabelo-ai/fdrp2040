#include "ctap2/clientpin.h"

#include "crypto/crypto_hal.h"
#include "ctap2/cbor_helpers.h"
#include "ctap2/ctap2.h"
#include "flash/flash_kv.h"

#include "qcbor/qcbor_spiffy_decode.h"

#include <string.h>

/* COSE alg for ECDH-ES + HKDF-256 (ClientPIN protocol 1 keyAgreement COSE_Key). */
#define COSE_ALG_ECDH_ES_HKDF_256 (-25)

#define KEY_PIN_HASH    "pin_hash"
#define KEY_PIN_RETRIES "pin_retries"

#define CLIENTPIN_PIN_TOKEN_LEN 32

static uint8_t s_ka_priv[32];
static uint8_t s_ka_pub[64];
static uint8_t s_pin_token[CLIENTPIN_PIN_TOKEN_LEN];
static int s_pin_token_valid;
static int s_ready;

static int reply_status(uint8_t *resp, size_t *resp_len, uint8_t status)
{
    if (*resp_len < 1) {
        return -1;
    }
    resp[0] = status;
    *resp_len = 1;
    return 0;
}

static int read_pin_hash(uint8_t hash[CLIENTPIN_PIN_HASH_LEN])
{
    size_t len = CLIENTPIN_PIN_HASH_LEN;

    if (flash_kv_get(KEY_PIN_HASH, hash, &len) != FLASH_KV_OK || len != CLIENTPIN_PIN_HASH_LEN) {
        return CLIENTPIN_ERR;
    }
    return CLIENTPIN_OK;
}

static int pin_is_set(void)
{
    uint8_t hash[CLIENTPIN_PIN_HASH_LEN];
    return read_pin_hash(hash) == CLIENTPIN_OK;
}

static int read_retries(uint8_t *retries)
{
    uint8_t value = CLIENTPIN_PIN_RETRIES_MAX;
    size_t len = sizeof(value);

    if (retries == NULL) {
        return CLIENTPIN_ERR;
    }
    if (flash_kv_get(KEY_PIN_RETRIES, &value, &len) == FLASH_KV_OK && len == sizeof(value)) {
        *retries = value;
    } else {
        *retries = CLIENTPIN_PIN_RETRIES_MAX;
    }
    return CLIENTPIN_OK;
}

static int write_retries(uint8_t retries)
{
    return flash_kv_set(KEY_PIN_RETRIES, &retries, sizeof(retries)) == FLASH_KV_OK ? CLIENTPIN_OK
                                                                                 : CLIENTPIN_ERR;
}

static int decrement_retries(uint8_t *remaining)
{
    uint8_t retries;

    if (read_retries(&retries) != CLIENTPIN_OK) {
        return CLIENTPIN_ERR;
    }
    if (retries > 0u) {
        retries--;
    }
    if (write_retries(retries) != CLIENTPIN_OK) {
        return CLIENTPIN_ERR;
    }
    if (remaining != NULL) {
        *remaining = retries;
    }
    return CLIENTPIN_OK;
}

static int constant_time_equal(const uint8_t *a, const uint8_t *b, size_t len)
{
    uint8_t diff = 0;

    for (size_t i = 0; i < len; i++) {
        diff |= (uint8_t)(a[i] ^ b[i]);
    }
    return diff == 0;
}

static int reply_status_with_retries(uint8_t *resp, size_t *resp_len, uint8_t status,
                                     uint8_t retries)
{
    cbor_encoder_t enc;
    size_t cbor_len = 0;

    if (*resp_len < 2) {
        return reply_status(resp, resp_len, status);
    }
    if (cbor_encoder_init(&enc, resp + 1, *resp_len - 1u) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, status);
    }
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_uint_to_map(&enc, 0x03, retries);
    cbor_encoder_close_map(&enc);
    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, status);
    }
    resp[0] = status;
    *resp_len = 1u + cbor_len;
    return 0;
}

static int handle_get_retries(uint8_t *resp, size_t *resp_len)
{
    uint8_t retries;

    if (read_retries(&retries) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    return reply_status_with_retries(resp, resp_len, CTAP2_OK, retries);
}

static int parse_cose_ec2_xy(QCBORDecodeContext *ctx, uint8_t peer_pub[64])
{
    UsefulBufC x;
    UsefulBufC y;

    QCBORDecode_GetByteStringInMapN(ctx, -2, &x);
    if (QCBORDecode_GetError(ctx) != QCBOR_SUCCESS || x.len != 32) {
        return CLIENTPIN_ERR;
    }
    QCBORDecode_GetByteStringInMapN(ctx, -3, &y);
    if (QCBORDecode_GetError(ctx) != QCBOR_SUCCESS || y.len != 32) {
        return CLIENTPIN_ERR;
    }
    memcpy(peer_pub, x.ptr, 32);
    memcpy(peer_pub + 32, y.ptr, 32);
    return CLIENTPIN_OK;
}

static int verify_pin_uv_auth(const uint8_t hmac_key[32], const uint8_t *msg, size_t msg_len,
                              const uint8_t *param, size_t param_len)
{
    uint8_t mac[32];

    if (param == NULL || param_len != 16) {
        return CLIENTPIN_ERR;
    }
    if (crypto_hmac_sha256(hmac_key, 32, msg, msg_len, mac) != 0) {
        return CLIENTPIN_ERR;
    }
    if (memcmp(mac, param, 16) != 0) {
        return CLIENTPIN_ERR;
    }
    return CLIENTPIN_OK;
}

static int store_pin(const uint8_t *pin, size_t pin_len)
{
    uint8_t digest[32];
    uint8_t retries = CLIENTPIN_PIN_RETRIES_MAX;

    if (crypto_sha256(pin, pin_len, digest) != 0) {
        return CLIENTPIN_ERR;
    }
    /* CTAP CurrentStoredPIN = LEFT(SHA-256(PIN), 16). */
    if (flash_kv_set(KEY_PIN_HASH, digest, CLIENTPIN_PIN_HASH_LEN) != FLASH_KV_OK) {
        return CLIENTPIN_ERR;
    }
    if (flash_kv_set(KEY_PIN_RETRIES, &retries, 1) != FLASH_KV_OK) {
        return CLIENTPIN_ERR;
    }
    s_pin_token_valid = 0;
    return CLIENTPIN_OK;
}

static int handle_get_key_agreement(uint8_t *resp, size_t *resp_len)
{
    cbor_encoder_t enc;
    size_t cbor_len = 0;
    size_t cap;

    if (!s_ready) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (*resp_len < 2) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    cap = *resp_len - 1u;
    if (cbor_encoder_init(&enc, resp + 1, cap) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    cbor_encoder_open_map(&enc);
    cbor_encoder_open_map_in_map(&enc, 0x01); /* keyAgreement: COSE_Key */
    cbor_encoder_add_int_to_map(&enc, 1, 2);  /* kty: EC2 */
    cbor_encoder_add_int_to_map(&enc, 3, COSE_ALG_ECDH_ES_HKDF_256);
    cbor_encoder_add_int_to_map(&enc, -1, 1); /* crv: P-256 */
    cbor_encoder_add_bytes_to_map(&enc, -2, s_ka_pub, 32);
    cbor_encoder_add_bytes_to_map(&enc, -3, s_ka_pub + 32, 32);
    cbor_encoder_close_map(&enc);
    cbor_encoder_close_map(&enc);
    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    resp[0] = CTAP2_OK;
    *resp_len = 1u + cbor_len;
    return 0;
}

static int handle_set_pin(const uint8_t peer_pub[64], const uint8_t *new_pin_enc, size_t new_pin_enc_len,
                          const uint8_t *pin_uv_auth, size_t pin_uv_auth_len, uint8_t *resp,
                          size_t *resp_len)
{
    uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN];
    uint8_t aes_key[CLIENTPIN_AES_KEY_LEN];
    uint8_t hmac_key[CLIENTPIN_HMAC_KEY_LEN];
    uint8_t iv[16];
    uint8_t padded[64];
    size_t pin_len;
    size_t i;

    if (pin_is_set()) {
        return reply_status(resp, resp_len, CTAP2_ERR_NOT_ALLOWED);
    }
    if (new_pin_enc == NULL || new_pin_enc_len != 64 || pin_uv_auth == NULL) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }

    if (clientpin_derive_shared_secret(peer_pub, shared, aes_key, hmac_key) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }
    if (verify_pin_uv_auth(hmac_key, new_pin_enc, new_pin_enc_len, pin_uv_auth, pin_uv_auth_len) !=
        CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    memset(iv, 0, sizeof(iv));
    if (crypto_aes256_cbc_decrypt(aes_key, iv, new_pin_enc, 64, padded) != 0) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    pin_len = 0;
    for (i = 0; i < sizeof(padded); i++) {
        if (padded[i] == 0) {
            pin_len = i;
            break;
        }
    }
    if (pin_len < CLIENTPIN_PIN_MIN_LEN || pin_len > CLIENTPIN_PIN_MAX_LEN) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    if (store_pin(padded, pin_len) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    return reply_status(resp, resp_len, CTAP2_OK);
}

static int handle_change_pin(const uint8_t peer_pub[64], const uint8_t *new_pin_enc,
                             size_t new_pin_enc_len, const uint8_t *pin_hash_enc,
                             size_t pin_hash_enc_len, const uint8_t *pin_uv_auth,
                             size_t pin_uv_auth_len, uint8_t *resp, size_t *resp_len)
{
    uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN];
    uint8_t aes_key[CLIENTPIN_AES_KEY_LEN];
    uint8_t hmac_key[CLIENTPIN_HMAC_KEY_LEN];
    uint8_t iv[16];
    uint8_t padded[64];
    uint8_t stored_hash[CLIENTPIN_PIN_HASH_LEN];
    uint8_t dec_hash[CLIENTPIN_PIN_HASH_LEN];
    uint8_t auth_msg[64 + CLIENTPIN_PIN_HASH_LEN];
    uint8_t retries;
    size_t pin_len;
    size_t i;

    if (!pin_is_set()) {
        return reply_status(resp, resp_len, CTAP2_ERR_NOT_ALLOWED);
    }
    if (new_pin_enc == NULL || new_pin_enc_len != 64 || pin_hash_enc == NULL ||
        pin_hash_enc_len != CLIENTPIN_PIN_HASH_LEN || pin_uv_auth == NULL) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }
    if (read_retries(&retries) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (retries == 0u) {
        return reply_status_with_retries(resp, resp_len, CTAP2_ERR_PIN_BLOCKED, 0);
    }
    if (read_pin_hash(stored_hash) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (clientpin_derive_shared_secret(peer_pub, shared, aes_key, hmac_key) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    memcpy(auth_msg, new_pin_enc, 64);
    memcpy(auth_msg + 64, pin_hash_enc, CLIENTPIN_PIN_HASH_LEN);
    if (verify_pin_uv_auth(hmac_key, auth_msg, sizeof(auth_msg), pin_uv_auth, pin_uv_auth_len) !=
        CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    memset(iv, 0, sizeof(iv));
    if (crypto_aes256_cbc_decrypt(aes_key, iv, pin_hash_enc, CLIENTPIN_PIN_HASH_LEN, dec_hash) !=
        0) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }
    if (!constant_time_equal(dec_hash, stored_hash, CLIENTPIN_PIN_HASH_LEN)) {
        if (decrement_retries(&retries) != CLIENTPIN_OK) {
            return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        }
        if (retries == 0u) {
            return reply_status_with_retries(resp, resp_len, CTAP2_ERR_PIN_BLOCKED, 0);
        }
        return reply_status_with_retries(resp, resp_len, CTAP2_ERR_PIN_INVALID, retries);
    }

    if (crypto_aes256_cbc_decrypt(aes_key, iv, new_pin_enc, 64, padded) != 0) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }
    pin_len = 0;
    for (i = 0; i < sizeof(padded); i++) {
        if (padded[i] == 0) {
            pin_len = i;
            break;
        }
    }
    if (pin_len < CLIENTPIN_PIN_MIN_LEN || pin_len > CLIENTPIN_PIN_MAX_LEN) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    if (store_pin(padded, pin_len) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    return reply_status(resp, resp_len, CTAP2_OK);
}

static int handle_get_pin_token(const uint8_t peer_pub[64], const uint8_t *pin_hash_enc,
                                size_t pin_hash_enc_len, uint8_t *resp, size_t *resp_len)
{
    uint8_t shared[CLIENTPIN_SHARED_SECRET_LEN];
    uint8_t aes_key[CLIENTPIN_AES_KEY_LEN];
    uint8_t hmac_key[CLIENTPIN_HMAC_KEY_LEN];
    uint8_t iv[16];
    uint8_t stored_hash[CLIENTPIN_PIN_HASH_LEN];
    uint8_t dec_hash[CLIENTPIN_PIN_HASH_LEN];
    uint8_t token[CLIENTPIN_PIN_TOKEN_LEN];
    uint8_t enc_token[CLIENTPIN_PIN_TOKEN_LEN];
    uint8_t retries;
    cbor_encoder_t enc;
    size_t cbor_len = 0;

    if (!pin_is_set()) {
        return reply_status(resp, resp_len, CTAP2_ERR_NOT_ALLOWED);
    }
    if (pin_hash_enc == NULL || pin_hash_enc_len != CLIENTPIN_PIN_HASH_LEN) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }
    if (read_retries(&retries) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (retries == 0u) {
        return reply_status_with_retries(resp, resp_len, CTAP2_ERR_PIN_BLOCKED, 0);
    }
    if (read_pin_hash(stored_hash) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (clientpin_derive_shared_secret(peer_pub, shared, aes_key, hmac_key) != CLIENTPIN_OK) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }

    memset(iv, 0, sizeof(iv));
    if (crypto_aes256_cbc_decrypt(aes_key, iv, pin_hash_enc, CLIENTPIN_PIN_HASH_LEN, dec_hash) !=
        0) {
        return reply_status(resp, resp_len, CTAP2_ERR_PIN_AUTH_INVALID);
    }
    if (!constant_time_equal(dec_hash, stored_hash, CLIENTPIN_PIN_HASH_LEN)) {
        if (decrement_retries(&retries) != CLIENTPIN_OK) {
            return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        }
        if (retries == 0u) {
            return reply_status_with_retries(resp, resp_len, CTAP2_ERR_PIN_BLOCKED, 0);
        }
        return reply_status_with_retries(resp, resp_len, CTAP2_ERR_PIN_INVALID, retries);
    }

    s_pin_token_valid = 0;
    if (crypto_random(token, sizeof(token)) != 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (crypto_aes256_cbc_encrypt(aes_key, iv, token, sizeof(token), enc_token) != 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    memcpy(s_pin_token, token, sizeof(s_pin_token));
    s_pin_token_valid = 1;

    if (*resp_len < 2 || cbor_encoder_init(&enc, resp + 1, *resp_len - 1u) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_bytes_to_map(&enc, 0x02, enc_token, sizeof(enc_token));
    cbor_encoder_close_map(&enc);
    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    resp[0] = CTAP2_OK;
    *resp_len = 1u + cbor_len;
    return 0;
}

int clientpin_init(void)
{
    s_pin_token_valid = 0;
    memset(s_pin_token, 0, sizeof(s_pin_token));
    if (crypto_p256_keypair(s_ka_priv, s_ka_pub) != 0) {
        s_ready = 0;
        return CLIENTPIN_ERR;
    }
    s_ready = 1;
    return CLIENTPIN_OK;
}

int clientpin_is_pin_set(void)
{
    return pin_is_set() ? 1 : 0;
}

int clientpin_get_agreement_public(uint8_t pub[64])
{
    if (!s_ready || pub == NULL) {
        return CLIENTPIN_ERR;
    }
    memcpy(pub, s_ka_pub, 64);
    return CLIENTPIN_OK;
}

int clientpin_derive_shared_secret(const uint8_t peer_pub[64],
                                   uint8_t shared_secret[CLIENTPIN_SHARED_SECRET_LEN],
                                   uint8_t aes_key[CLIENTPIN_AES_KEY_LEN],
                                   uint8_t hmac_key[CLIENTPIN_HMAC_KEY_LEN])
{
    uint8_t shared_xy[64];

    if (!s_ready || peer_pub == NULL || shared_secret == NULL || aes_key == NULL ||
        hmac_key == NULL) {
        return CLIENTPIN_ERR;
    }

    /* ECDH → Z in shared_xy[0..31] (x-coordinate). */
    if (crypto_ecdh_p256(s_ka_priv, peer_pub, shared_xy) != 0) {
        return CLIENTPIN_ERR;
    }

    /* pinUvAuthProtocol 1 kdf(Z) = SHA-256(Z). */
    if (crypto_sha256(shared_xy, 32, shared_secret) != 0) {
        return CLIENTPIN_ERR;
    }
    memcpy(aes_key, shared_secret, CLIENTPIN_AES_KEY_LEN);
    memcpy(hmac_key, shared_secret, CLIENTPIN_HMAC_KEY_LEN);
    return CLIENTPIN_OK;
}

int clientpin_verify_cbor_request(const uint8_t *params, size_t params_len, int64_t param_label,
                                  int64_t protocol_label, const uint8_t *signed_msg,
                                  size_t signed_msg_len)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded = {params, params_len};
    UsefulBufC param = {NULL, 0};
    int64_t protocol = 0;
    QCBORError param_err;
    QCBORError protocol_err;
    uint8_t retries;
    uint8_t mac[32];
    int have_param;
    int have_protocol;

    if (!pin_is_set()) {
        return CTAP2_OK;
    }
    if (params == NULL || params_len == 0) {
        return CTAP2_ERR_PIN_REQUIRED;
    }
    if (read_retries(&retries) != CLIENTPIN_OK) {
        return CTAP1_ERR_INVALID_COMMAND;
    }
    if (retries == 0u) {
        return CTAP2_ERR_PIN_BLOCKED;
    }

    QCBORDecode_Init(&ctx, encoded, QCBOR_DECODE_MODE_NORMAL);
    QCBORDecode_EnterMap(&ctx, NULL);

    QCBORDecode_GetByteStringInMapN(&ctx, param_label, &param);
    param_err = QCBORDecode_GetAndResetError(&ctx);
    QCBORDecode_GetInt64InMapN(&ctx, protocol_label, &protocol);
    protocol_err = QCBORDecode_GetAndResetError(&ctx);

    QCBORDecode_ExitMap(&ctx);
    (void)QCBORDecode_Finish(&ctx);

    if ((param_err != QCBOR_SUCCESS && param_err != QCBOR_ERR_LABEL_NOT_FOUND) ||
        (protocol_err != QCBOR_SUCCESS && protocol_err != QCBOR_ERR_LABEL_NOT_FOUND)) {
        return CTAP2_ERR_INVALID_CBOR;
    }
    have_param = param_err == QCBOR_SUCCESS;
    have_protocol = protocol_err == QCBOR_SUCCESS;
    if (!have_param || !have_protocol) {
        return CTAP2_ERR_PIN_REQUIRED;
    }
    if (protocol != CLIENTPIN_PROTOCOL_1 || param.len != 16 || param.ptr == NULL ||
        signed_msg == NULL || !s_pin_token_valid) {
        return CTAP2_ERR_PIN_AUTH_INVALID;
    }
    if (crypto_hmac_sha256(s_pin_token, sizeof(s_pin_token), signed_msg, signed_msg_len, mac) !=
        0) {
        return CTAP2_ERR_PIN_AUTH_INVALID;
    }
    if (!constant_time_equal(mac, (const uint8_t *)param.ptr, 16)) {
        return CTAP2_ERR_PIN_AUTH_INVALID;
    }
    return CTAP2_OK;
}

int clientpin_handle(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded;
    uint64_t protocol = 0;
    uint64_t sub = 0;
    uint8_t peer_pub[64];
    int have_peer = 0;
    UsefulBufC new_pin_enc = {NULL, 0};
    UsefulBufC pin_hash_enc = {NULL, 0};
    UsefulBufC pin_uv_auth = {NULL, 0};
    QCBORError err;

    if (resp == NULL || resp_len == NULL || *resp_len == 0) {
        return -1;
    }
    if (params == NULL || params_len == 0) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }

    encoded.ptr = params;
    encoded.len = params_len;
    QCBORDecode_Init(&ctx, encoded, QCBOR_DECODE_MODE_NORMAL);
    QCBORDecode_EnterMap(&ctx, NULL);

    QCBORDecode_GetUInt64InMapN(&ctx, 0x01, &protocol);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }
    if (protocol != CLIENTPIN_PROTOCOL_1) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    QCBORDecode_GetUInt64InMapN(&ctx, 0x02, &sub);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }

    QCBORDecode_EnterMapFromMapN(&ctx, 0x03);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err == QCBOR_SUCCESS) {
        if (parse_cose_ec2_xy(&ctx, peer_pub) != CLIENTPIN_OK) {
            return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
        }
        have_peer = 1;
        QCBORDecode_ExitMap(&ctx);
        (void)QCBORDecode_GetAndResetError(&ctx);
    } else if (err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return reply_status(resp, resp_len, CTAP2_ERR_INVALID_CBOR);
    }

    QCBORDecode_GetByteStringInMapN(&ctx, 0x04, &pin_uv_auth);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err != QCBOR_SUCCESS && err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return reply_status(resp, resp_len, CTAP2_ERR_INVALID_CBOR);
    }

    QCBORDecode_GetByteStringInMapN(&ctx, 0x05, &new_pin_enc);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err != QCBOR_SUCCESS && err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return reply_status(resp, resp_len, CTAP2_ERR_INVALID_CBOR);
    }

    QCBORDecode_GetByteStringInMapN(&ctx, 0x06, &pin_hash_enc);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err != QCBOR_SUCCESS && err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return reply_status(resp, resp_len, CTAP2_ERR_INVALID_CBOR);
    }

    QCBORDecode_ExitMap(&ctx);
    (void)QCBORDecode_Finish(&ctx);

    switch ((uint8_t)sub) {
    case CLIENTPIN_SUB_GET_RETRIES:
        return handle_get_retries(resp, resp_len);
    case CLIENTPIN_SUB_GET_KEY_AGREEMENT:
        return handle_get_key_agreement(resp, resp_len);
    case CLIENTPIN_SUB_SET_PIN:
        if (!have_peer) {
            return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
        }
        return handle_set_pin(peer_pub, (const uint8_t *)new_pin_enc.ptr, new_pin_enc.len,
                              (const uint8_t *)pin_uv_auth.ptr, pin_uv_auth.len, resp, resp_len);
    case CLIENTPIN_SUB_CHANGE_PIN:
        if (!have_peer) {
            return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
        }
        return handle_change_pin(peer_pub, (const uint8_t *)new_pin_enc.ptr, new_pin_enc.len,
                                 (const uint8_t *)pin_hash_enc.ptr, pin_hash_enc.len,
                                 (const uint8_t *)pin_uv_auth.ptr, pin_uv_auth.len, resp,
                                 resp_len);
    case CLIENTPIN_SUB_GET_PIN_TOKEN:
        if (!have_peer) {
            return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
        }
        return handle_get_pin_token(peer_pub, (const uint8_t *)pin_hash_enc.ptr,
                                    pin_hash_enc.len, resp, resp_len);
    default:
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
}
