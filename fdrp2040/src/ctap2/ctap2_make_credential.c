#include "ctap2/ctap2_make_credential.h"

#include "board/user_presence.h"
#include "cred/credential.h"
#include "cred/resident.h"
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
#define FLAG_AT 0x40u
#define COSE_ALG_ES256 (-7)

static int reply_status(uint8_t *resp, size_t *resp_len, uint8_t status)
{
    if (*resp_len < 1) {
        return -1;
    }
    resp[0] = status;
    *resp_len = 1;
    return 0;
}

static void write_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xffu);
    p[1] = (uint8_t)(v & 0xffu);
}

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

/* Encode ECDSA P-256 r||s as ASN.1 DER SEQUENCE for packed attStmt. */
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

static int encode_cose_key(const uint8_t pub[64], uint8_t *out, size_t out_cap, size_t *out_len)
{
    cbor_encoder_t enc;

    if (cbor_encoder_init(&enc, out, out_cap) != CBOR_HELPER_OK) {
        return -1;
    }
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_int_to_map(&enc, 1, 2);            /* kty: EC2 */
    cbor_encoder_add_int_to_map(&enc, 3, COSE_ALG_ES256); /* alg */
    cbor_encoder_add_int_to_map(&enc, -1, 1);           /* crv: P-256 */
    cbor_encoder_add_bytes_to_map(&enc, -2, pub, 32);   /* x */
    cbor_encoder_add_bytes_to_map(&enc, -3, pub + 32, 32); /* y */
    cbor_encoder_close_map(&enc);
    return cbor_encoder_finish(&enc, out_len) == CBOR_HELPER_OK ? 0 : -1;
}

static int parse_make_credential(const uint8_t *params, size_t params_len,
                                 const uint8_t **client_data_hash, size_t *client_data_hash_len,
                                 UsefulBufC *rp_id, bool *rk_true, bool *have_es256,
                                 UsefulBufC *user_id, UsefulBufC *user_name,
                                 UsefulBufC *user_display_name)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded = {params, params_len};
    UsefulBufC cdh;
    UsefulBufC rp_id_local;
    UsefulBufC user_id_local = {NULL, 0};
    UsefulBufC user_name_local = {NULL, 0};
    UsefulBufC user_display_local = {NULL, 0};
    bool rk = false;
    bool es256 = false;
    QCBORError err;

    *rk_true = false;
    *have_es256 = false;
    *user_id = user_id_local;
    *user_name = user_name_local;
    *user_display_name = user_display_local;

    QCBORDecode_Init(&ctx, encoded, QCBOR_DECODE_MODE_NORMAL);
    QCBORDecode_EnterMap(&ctx, NULL);

    QCBORDecode_GetByteStringInMapN(&ctx, 0x01, &cdh);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS || cdh.len != 32) {
        return CTAP2_ERR_MISSING_PARAMETER;
    }
    *client_data_hash = (const uint8_t *)cdh.ptr;
    *client_data_hash_len = cdh.len;

    QCBORDecode_EnterMapFromMapN(&ctx, 0x02);
    QCBORDecode_GetTextStringInMapSZ(&ctx, "id", &rp_id_local);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS || rp_id_local.len == 0) {
        return CTAP2_ERR_MISSING_PARAMETER;
    }
    *rp_id = rp_id_local;
    QCBORDecode_ExitMap(&ctx);

    QCBORDecode_EnterMapFromMapN(&ctx, 0x03);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS) {
        return CTAP2_ERR_MISSING_PARAMETER;
    }
    QCBORDecode_GetByteStringInMapSZ(&ctx, "id", &user_id_local);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS || user_id_local.len == 0) {
        return CTAP2_ERR_MISSING_PARAMETER;
    }
    (void)QCBORDecode_GetAndResetError(&ctx);
    QCBORDecode_GetTextStringInMapSZ(&ctx, "name", &user_name_local);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err != QCBOR_SUCCESS && err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return CTAP2_ERR_INVALID_CBOR;
    }
    QCBORDecode_GetTextStringInMapSZ(&ctx, "displayName", &user_display_local);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err != QCBOR_SUCCESS && err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return CTAP2_ERR_INVALID_CBOR;
    }
    *user_id = user_id_local;
    *user_name = user_name_local;
    *user_display_name = user_display_local;
    QCBORDecode_ExitMap(&ctx);

    QCBORDecode_EnterArrayFromMapN(&ctx, 0x04);
    if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS) {
        return CTAP2_ERR_MISSING_PARAMETER;
    }
    for (;;) {
        int64_t alg = 0;
        QCBORDecode_EnterMap(&ctx, NULL);
        err = QCBORDecode_GetAndResetError(&ctx);
        if (err == QCBOR_ERR_NO_MORE_ITEMS) {
            break;
        }
        if (err != QCBOR_SUCCESS) {
            return CTAP2_ERR_INVALID_CBOR;
        }
        QCBORDecode_GetInt64InMapSZ(&ctx, "alg", &alg);
        if (QCBORDecode_GetError(&ctx) == QCBOR_SUCCESS && alg == COSE_ALG_ES256) {
            es256 = true;
        }
        QCBORDecode_GetAndResetError(&ctx);
        QCBORDecode_ExitMap(&ctx);
        if (QCBORDecode_GetError(&ctx) != QCBOR_SUCCESS) {
            return CTAP2_ERR_INVALID_CBOR;
        }
    }
    QCBORDecode_ExitArray(&ctx);
    *have_es256 = es256;

    QCBORDecode_EnterMapFromMapN(&ctx, 0x07);
    err = QCBORDecode_GetAndResetError(&ctx);
    if (err == QCBOR_SUCCESS) {
        QCBORDecode_GetBoolInMapSZ(&ctx, "rk", &rk);
        err = QCBORDecode_GetAndResetError(&ctx);
        if (err == QCBOR_SUCCESS) {
            *rk_true = rk;
        } else if (err != QCBOR_ERR_LABEL_NOT_FOUND) {
            return CTAP2_ERR_INVALID_CBOR;
        }
        QCBORDecode_ExitMap(&ctx);
    } else if (err != QCBOR_ERR_LABEL_NOT_FOUND) {
        return CTAP2_ERR_INVALID_CBOR;
    }

    QCBORDecode_ExitMap(&ctx);
    (void)QCBORDecode_Finish(&ctx);
    return CTAP2_OK;
}

int ctap2_make_credential(const uint8_t *params, size_t params_len, uint8_t *resp,
                          size_t *resp_len)
{
    const uint8_t *client_data_hash = NULL;
    size_t client_data_hash_len = 0;
    UsefulBufC rp_id;
    UsefulBufC user_id = {NULL, 0};
    UsefulBufC user_name = {NULL, 0};
    UsefulBufC user_display_name = {NULL, 0};
    bool rk_true = false;
    bool have_es256 = false;
    int pin_verified = 0;
    int parse_rc;
    uint8_t rp_id_hash[32];
    uint8_t master_key[PROVISION_MASTER_KEY_LEN];
    uint8_t aaguid[PROVISION_AAGUID_LEN];
    uint8_t cred_id[CRED_ID_LEN];
    size_t cred_id_len;
    uint8_t priv[32];
    uint8_t pub[64];
    uint8_t cose[128];
    size_t cose_len = 0;
    uint8_t auth_data[512];
    size_t auth_off = 0;
    uint8_t sig_msg[512 + 32];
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

    parse_rc = parse_make_credential(params, params_len, &client_data_hash, &client_data_hash_len,
                                     &rp_id, &rk_true, &have_es256, &user_id, &user_name,
                                     &user_display_name);
    if (parse_rc != CTAP2_OK) {
        return reply_status(resp, resp_len, (uint8_t)parse_rc);
    }
    if (!have_es256) {
        return reply_status(resp, resp_len, CTAP2_ERR_UNSUPPORTED_ALGORITHM);
    }

    pin_verified = clientpin_is_pin_set() != 0;
    if (pin_verified) {
        int pin_rc = clientpin_verify_cbor_request(params, params_len, 0x08, 0x09,
                                                    client_data_hash, client_data_hash_len);
        if (pin_rc != CTAP2_OK) {
            return reply_status(resp, resp_len, (uint8_t)pin_rc);
        }
    }

    ctaphid_keepalive_arm(CTAPHID_KEEPALIVE_STATUS_UPNEEDED);
    if (!up_wait_for_present(CTAP2_UP_TIMEOUT_MS)) {
        ctaphid_keepalive_disarm();
        return reply_status(resp, resp_len, CTAP2_ERR_USER_ACTION_TIMEOUT);
    }
    ctaphid_keepalive_disarm();

    if (crypto_sha256((const uint8_t *)rp_id.ptr, rp_id.len, rp_id_hash) != 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (provision_get_master_key(master_key) != PROVISION_OK ||
        provision_get_aaguid(aaguid) != PROVISION_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (rk_true) {
        int rk_rc = resident_store_new(
            master_key, rp_id_hash, (const uint8_t *)user_id.ptr, user_id.len,
            (const uint8_t *)user_name.ptr, user_name.len,
            (const uint8_t *)user_display_name.ptr, user_display_name.len, cred_id, pub, priv);
        if (rk_rc == RESIDENT_ERR_FULL) {
            return reply_status(resp, resp_len, CTAP2_ERR_KEY_STORE_FULL);
        }
        if (rk_rc != RESIDENT_OK) {
            return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        }
        cred_id_len = RESIDENT_CRED_ID_LEN;
    } else {
        if (cred_make_nonresident(master_key, rp_id_hash, cred_id, priv, pub) != CRED_OK) {
            return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        }
        cred_id_len = CRED_ID_LEN;
    }
    if (encode_cose_key(pub, cose, sizeof(cose), &cose_len) != 0) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    memcpy(auth_data, rp_id_hash, 32);
    auth_off = 32;
    auth_data[auth_off++] = (uint8_t)(FLAG_UP | FLAG_AT | (pin_verified ? FLAG_UV : 0));
    write_be32(auth_data + auth_off, 0);
    auth_off += 4;
    memcpy(auth_data + auth_off, aaguid, 16);
    auth_off += 16;
    write_be16(auth_data + auth_off, (uint16_t)cred_id_len);
    auth_off += 2;
    memcpy(auth_data + auth_off, cred_id, cred_id_len);
    auth_off += cred_id_len;
    if (auth_off + cose_len > sizeof(auth_data)) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    memcpy(auth_data + auth_off, cose, cose_len);
    auth_off += cose_len;

    if (auth_off + client_data_hash_len > sizeof(sig_msg)) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    memcpy(sig_msg, auth_data, auth_off);
    memcpy(sig_msg + auth_off, client_data_hash, client_data_hash_len);
    if (crypto_sha256(sig_msg, auth_off + client_data_hash_len, hash) != 0 ||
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
    cbor_encoder_add_text_to_map(&enc, 0x01, "packed");
    cbor_encoder_add_bytes_to_map(&enc, 0x02, auth_data, auth_off);
    cbor_encoder_open_map_in_map(&enc, 0x03);
    cbor_encoder_add_int_to_map_sz(&enc, "alg", COSE_ALG_ES256);
    cbor_encoder_add_bytes_to_map_sz(&enc, "sig", sig_der, sig_der_len);
    cbor_encoder_close_map(&enc);
    cbor_encoder_close_map(&enc);
    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    resp[0] = CTAP2_OK;
    *resp_len = 1u + cbor_len;
    return 0;
}
