#include "ctap2/ctap2_get_assertion.h"

#include "board/user_presence.h"
#include "cred/credential.h"
#include "crypto/crypto_hal.h"
#include "ctap2/cbor_helpers.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "ctaphid/ctaphid.h"

#include "qcbor/qcbor_spiffy_decode.h"

#include <string.h>

#define CTAP2_UP_TIMEOUT_MS 60000u
#define FLAG_UP 0x01u
#define FLAG_UV 0x04u

static int reply_status(uint8_t *resp, size_t *resp_len, uint8_t status)
{
    if (*resp_len < 1) {
        return -1;
    }
    resp[0] = status;
    *resp_len = 1;
    return 0;
}

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

static size_t ecdsa_rs_to_der(const uint8_t rs[64], uint8_t *der, size_t der_cap)
{
    uint8_t r[33];
    uint8_t s[33];
    size_t r_len = 32;
    size_t s_len = 32;
    size_t r_off = 0;
    size_t s_off = 0;
    size_t seq_len;
    size_t total;

    while (r_off < 31 && rs[r_off] == 0) {
        r_off++;
        r_len--;
    }
    while (s_off < 31 && rs[32 + s_off] == 0) {
        s_off++;
        s_len--;
    }
    if (rs[r_off] & 0x80u) {
        r[0] = 0;
        memcpy(r + 1, rs + r_off, r_len);
        r_len++;
    } else {
        memcpy(r, rs + r_off, r_len);
    }
    if (rs[32 + s_off] & 0x80u) {
        s[0] = 0;
        memcpy(s + 1, rs + 32 + s_off, s_len);
        s_len++;
    } else {
        memcpy(s, rs + 32 + s_off, s_len);
    }

    seq_len = 2u + r_len + 2u + s_len;
    total = 2u + seq_len;
    if (der_cap < total || seq_len > 127u) {
        return 0;
    }
    der[0] = 0x30;
    der[1] = (uint8_t)seq_len;
    der[2] = 0x02;
    der[3] = (uint8_t)r_len;
    memcpy(der + 4, r, r_len);
    der[4 + r_len] = 0x02;
    der[5 + r_len] = (uint8_t)s_len;
    memcpy(der + 6 + r_len, s, s_len);
    return total;
}

static int find_allowlist_cred(QCBORDecodeContext *ctx, const uint8_t master_key[32],
                               const uint8_t rp_id_hash[32], uint8_t cred_id_out[CRED_ID_LEN],
                               int *found)
{
    QCBORError err;

    *found = 0;
    QCBORDecode_EnterArrayFromMapN(ctx, 0x03);
    err = QCBORDecode_GetAndResetError(ctx);
    if (err == QCBOR_ERR_LABEL_NOT_FOUND) {
        return CTAP2_ERR_NO_CREDENTIALS;
    }
    if (err != QCBOR_SUCCESS) {
        return CTAP2_ERR_INVALID_CBOR;
    }

    for (;;) {
        UsefulBufC id;

        QCBORDecode_EnterMap(ctx, NULL);
        err = QCBORDecode_GetAndResetError(ctx);
        if (err == QCBOR_ERR_NO_MORE_ITEMS) {
            break;
        }
        if (err != QCBOR_SUCCESS) {
            return CTAP2_ERR_INVALID_CBOR;
        }

        QCBORDecode_GetByteStringInMapSZ(ctx, "id", &id);
        if (QCBORDecode_GetError(ctx) == QCBOR_SUCCESS && id.len == CRED_ID_LEN &&
            cred_verify_id(master_key, (const uint8_t *)id.ptr, id.len, rp_id_hash) == CRED_OK) {
            memcpy(cred_id_out, id.ptr, CRED_ID_LEN);
            *found = 1;
            QCBORDecode_GetAndResetError(ctx);
            QCBORDecode_ExitMap(ctx);
            QCBORDecode_ExitArray(ctx);
            (void)QCBORDecode_GetAndResetError(ctx);
            return CTAP2_OK;
        }
        QCBORDecode_GetAndResetError(ctx);
        QCBORDecode_ExitMap(ctx);
        if (QCBORDecode_GetError(ctx) != QCBOR_SUCCESS) {
            return CTAP2_ERR_INVALID_CBOR;
        }
    }

    QCBORDecode_ExitArray(ctx);
    return CTAP2_ERR_NO_CREDENTIALS;
}

int ctap2_get_assertion(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded;
    UsefulBufC rp_id;
    UsefulBufC cdh;
    uint8_t rp_id_hash[32];
    uint8_t master_key[PROVISION_MASTER_KEY_LEN];
    uint8_t cred_id[CRED_ID_LEN];
    uint8_t priv[32];
    uint8_t pub[64];
    int found = 0;
    int allow_rc;
    int pin_verified = 0;
    uint32_t sign_count = 0;
    uint8_t auth_data[37];
    uint8_t sig_msg[37 + 32];
    uint8_t hash[32];
    uint8_t sig_rs[64];
    uint8_t sig_der[72];
    size_t sig_der_len;
    cbor_encoder_t enc;
    size_t cbor_len = 0;
    size_t cap;

    if (params == NULL || params_len == 0) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }

    encoded.ptr = params;
    encoded.len = params_len;
    QCBORDecode_Init(&ctx, encoded, QCBOR_DECODE_MODE_NORMAL);
    QCBORDecode_EnterMap(&ctx, NULL);

    QCBORDecode_GetTextStringInMapN(&ctx, 0x01, &rp_id);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS || rp_id.len == 0) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }

    QCBORDecode_GetByteStringInMapN(&ctx, 0x02, &cdh);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS || cdh.len != 32) {
        return reply_status(resp, resp_len, CTAP2_ERR_MISSING_PARAMETER);
    }

    if (provision_get_master_key(master_key) != PROVISION_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    pin_verified = clientpin_is_pin_set() != 0;
    if (pin_verified) {
        int pin_rc = clientpin_verify_cbor_request(params, params_len, 0x06, 0x07,
                                                    (const uint8_t *)cdh.ptr, cdh.len);
        if (pin_rc != CTAP2_OK) {
            return reply_status(resp, resp_len, (uint8_t)pin_rc);
        }
    }
    if (crypto_sha256((const uint8_t *)rp_id.ptr, rp_id.len, rp_id_hash) != 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    allow_rc = find_allowlist_cred(&ctx, master_key, rp_id_hash, cred_id, &found);
    if (allow_rc != CTAP2_OK || !found) {
        return reply_status(resp, resp_len, (uint8_t)allow_rc);
    }

    QCBORDecode_ExitMap(&ctx);
    (void)QCBORDecode_Finish(&ctx);

    ctaphid_keepalive_arm(CTAPHID_KEEPALIVE_STATUS_UPNEEDED);
    if (!up_wait_for_present(CTAP2_UP_TIMEOUT_MS)) {
        ctaphid_keepalive_disarm();
        return reply_status(resp, resp_len, CTAP2_ERR_USER_ACTION_TIMEOUT);
    }
    ctaphid_keepalive_disarm();

    if (cred_derive_from_id(master_key, cred_id, priv, pub) != CRED_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    if (provision_get_sign_count(&sign_count) != PROVISION_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (sign_count == 0xffffffffu) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    sign_count++;
    if (provision_set_sign_count(sign_count) != PROVISION_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    memcpy(auth_data, rp_id_hash, 32);
    auth_data[32] = (uint8_t)(FLAG_UP | (pin_verified ? FLAG_UV : 0));
    write_be32(auth_data + 33, sign_count);

    memcpy(sig_msg, auth_data, sizeof(auth_data));
    memcpy(sig_msg + sizeof(auth_data), cdh.ptr, 32);
    if (crypto_sha256(sig_msg, sizeof(sig_msg), hash) != 0 ||
        crypto_ecdsa_p256_sign(priv, hash, sig_rs) != 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    sig_der_len = ecdsa_rs_to_der(sig_rs, sig_der, sizeof(sig_der));
    if (sig_der_len == 0) {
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
    cbor_encoder_open_map_in_map(&enc, 0x01);
    cbor_encoder_add_text_to_map_sz(&enc, "type", "public-key");
    cbor_encoder_add_bytes_to_map_sz(&enc, "id", cred_id, CRED_ID_LEN);
    cbor_encoder_close_map(&enc);
    cbor_encoder_add_bytes_to_map(&enc, 0x02, auth_data, sizeof(auth_data));
    cbor_encoder_add_bytes_to_map(&enc, 0x03, sig_der, sig_der_len);
    cbor_encoder_close_map(&enc);

    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    resp[0] = CTAP2_OK;
    *resp_len = 1u + cbor_len;
    return 0;
}
