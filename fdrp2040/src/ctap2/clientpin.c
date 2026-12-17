#include "ctap2/clientpin.h"

#include "crypto/crypto_hal.h"
#include "ctap2/cbor_helpers.h"
#include "ctap2/ctap2.h"

#include "qcbor/qcbor_spiffy_decode.h"

#include <string.h>

/* COSE alg for ECDH-ES + HKDF-256 (CTAP2 ClientPIN protocol 1 keyAgreement). */
#define COSE_ALG_ECDH_ES_HKDF_256 (-25)

static uint8_t s_ka_priv[32];
static uint8_t s_ka_pub[64];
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

int clientpin_init(void)
{
    if (crypto_p256_keypair(s_ka_priv, s_ka_pub) != 0) {
        s_ready = 0;
        return CLIENTPIN_ERR;
    }
    s_ready = 1;
    return CLIENTPIN_OK;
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

int clientpin_handle(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded;
    uint64_t protocol = 0;
    uint64_t sub = 0;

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

    QCBORDecode_ExitMap(&ctx);
    (void)QCBORDecode_Finish(&ctx);

    switch ((uint8_t)sub) {
    case CLIENTPIN_SUB_GET_KEY_AGREEMENT:
        return handle_get_key_agreement(resp, resp_len);
    default:
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
}
