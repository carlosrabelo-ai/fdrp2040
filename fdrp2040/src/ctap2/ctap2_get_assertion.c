#include "ctap2/ctap2_get_assertion.h"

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

typedef struct {
    uint8_t cred_id[CRED_ID_LEN];
    size_t cred_id_len;
    uint8_t priv[32];
    uint8_t pub[64];
    int resident_slot;
    resident_credential_t resident;
} selected_cred_t;

typedef struct {
    int active;
    uint8_t rp_id_hash[32];
    uint8_t client_data_hash[32];
    uint8_t flags;
    int next_slot;
} assertion_cursor_t;

static assertion_cursor_t s_cursor;

void ctap2_get_assertion_clear_cursor(void)
{
    memset(&s_cursor, 0, sizeof(s_cursor));
}

static int encode_assertion_response(const selected_cred_t *sel, const uint8_t rp_id_hash[32],
                                     const uint8_t client_data_hash[32], uint8_t flags,
                                     uint32_t sign_count, size_t number_of_credentials,
                                     uint8_t *resp, size_t *resp_len)
{
    uint8_t auth_data[37];
    uint8_t sig_msg[37 + 32];
    uint8_t hash[32];
    uint8_t sig_rs[64];
    uint8_t sig_der[72];
    size_t sig_der_len;
    cbor_encoder_t enc;
    size_t cbor_len = 0;
    size_t cap;

    memcpy(auth_data, rp_id_hash, 32);
    auth_data[32] = flags;
    write_be32(auth_data + 33, sign_count);

    memcpy(sig_msg, auth_data, sizeof(auth_data));
    memcpy(sig_msg + sizeof(auth_data), client_data_hash, 32);
    if (crypto_sha256(sig_msg, sizeof(sig_msg), hash) != 0 ||
        crypto_ecdsa_p256_sign(sel->priv, hash, sig_rs) != 0) {
        reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        return -1;
    }
    sig_der_len = ecdsa_rs_to_der(sig_rs, sig_der, sizeof(sig_der));
    if (sig_der_len == 0) {
        reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        return -1;
    }

    if (*resp_len < 2) {
        reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        return -1;
    }
    cap = *resp_len - 1u;
    if (cbor_encoder_init(&enc, resp + 1, cap) != CBOR_HELPER_OK) {
        reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        return -1;
    }

    cbor_encoder_open_map(&enc);
    cbor_encoder_open_map_in_map(&enc, 0x01);
    cbor_encoder_add_text_to_map_sz(&enc, "type", "public-key");
    cbor_encoder_add_bytes_to_map_sz(&enc, "id", sel->cred_id, sel->cred_id_len);
    cbor_encoder_close_map(&enc);
    cbor_encoder_add_bytes_to_map(&enc, 0x02, auth_data, sizeof(auth_data));
    cbor_encoder_add_bytes_to_map(&enc, 0x03, sig_der, sig_der_len);
    if (sel->resident_slot >= 0) {
        cbor_encoder_open_map_in_map(&enc, 0x04);
        cbor_encoder_add_bytes_to_map_sz(&enc, "id", sel->resident.user_id,
                                         sel->resident.user_id_len);
        cbor_encoder_add_text_to_map_sz(&enc, "name", sel->resident.user_name);
        cbor_encoder_add_text_to_map_sz(&enc, "displayName", sel->resident.user_display_name);
        cbor_encoder_close_map(&enc);
    }
    if (number_of_credentials > 1) {
        cbor_encoder_add_uint_to_map(&enc, 0x05, (uint64_t)number_of_credentials);
    }
    cbor_encoder_close_map(&enc);

    if (cbor_encoder_finish(&enc, &cbor_len) != CBOR_HELPER_OK) {
        reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        return -1;
    }

    resp[0] = CTAP2_OK;
    *resp_len = 1u + cbor_len;
    return 0;
}

static int select_credential_from_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                                     const uint8_t *cred_id, size_t cred_id_len,
                                     selected_cred_t *sel, int *matched)
{
    int slot = -1;
    resident_credential_t entry;
    uint8_t priv[32];

    *matched = 0;
    if (cred_id == NULL || cred_id_len == 0) {
        return CTAP2_OK;
    }
    if (resident_find_by_cred_id(master_key, rp_id_hash, cred_id, cred_id_len, &slot, &entry,
                                 priv) == RESIDENT_OK) {
        memset(sel, 0, sizeof(*sel));
        memcpy(sel->cred_id, entry.cred_id, RESIDENT_CRED_ID_LEN);
        sel->cred_id_len = RESIDENT_CRED_ID_LEN;
        memcpy(sel->priv, priv, sizeof(sel->priv));
        memcpy(sel->pub, entry.public_key, sizeof(sel->pub));
        sel->resident_slot = slot;
        sel->resident = entry;
        memset(priv, 0, sizeof(priv));
        *matched = 1;
        return CTAP2_OK;
    }
    if (cred_id_len == CRED_ID_LEN &&
        cred_verify_id(master_key, cred_id, cred_id_len, rp_id_hash) == CRED_OK) {
        uint8_t derived_priv[32];
        uint8_t derived_pub[64];

        if (cred_derive_from_id(master_key, cred_id, derived_priv, derived_pub) != CRED_OK) {
            return CTAP2_ERR_INVALID_CBOR;
        }
        memset(sel, 0, sizeof(*sel));
        memcpy(sel->cred_id, cred_id, CRED_ID_LEN);
        sel->cred_id_len = CRED_ID_LEN;
        memcpy(sel->priv, derived_priv, sizeof(sel->priv));
        memcpy(sel->pub, derived_pub, sizeof(sel->pub));
        sel->resident_slot = -1;
        memset(derived_priv, 0, sizeof(derived_priv));
        *matched = 1;
    }
    return CTAP2_OK;
}

static int find_allowlist_cred(QCBORDecodeContext *ctx, const uint8_t master_key[32],
                               const uint8_t rp_id_hash[32], selected_cred_t *sel, int *found,
                               int *had_list)
{
    QCBORError err;

    *found = 0;
    *had_list = 0;
    QCBORDecode_EnterArrayFromMapN(ctx, 0x03);
    err = QCBORDecode_GetAndResetError(ctx);
    if (err == QCBOR_ERR_LABEL_NOT_FOUND) {
        return CTAP2_OK;
    }
    if (err != QCBOR_SUCCESS) {
        return CTAP2_ERR_INVALID_CBOR;
    }
    *had_list = 1;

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
        if (QCBORDecode_GetError(ctx) == QCBOR_SUCCESS) {
            int matched = 0;
            int rc = select_credential_from_id(master_key, rp_id_hash, (const uint8_t *)id.ptr,
                                               id.len, sel, &matched);
            if (rc != CTAP2_OK) {
                QCBORDecode_GetAndResetError(ctx);
                return rc;
            }
            if (matched) {
                QCBORDecode_GetAndResetError(ctx);
                QCBORDecode_ExitMap(ctx);
                QCBORDecode_ExitArray(ctx);
                (void)QCBORDecode_GetAndResetError(ctx);
                *found = 1;
                return CTAP2_OK;
            }
        }
        QCBORDecode_GetAndResetError(ctx);
        QCBORDecode_ExitMap(ctx);
        if (QCBORDecode_GetError(ctx) != QCBOR_SUCCESS) {
            return CTAP2_ERR_INVALID_CBOR;
        }
    }

    QCBORDecode_ExitArray(ctx);
    return CTAP2_OK;
}

int ctap2_get_assertion(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded;
    UsefulBufC rp_id;
    UsefulBufC cdh;
    uint8_t rp_id_hash[32];
    uint8_t master_key[PROVISION_MASTER_KEY_LEN];
    selected_cred_t sel;
    int found = 0;
    int had_list = 0;
    int allow_rc;
    int pin_verified = 0;
    int resident_count = 0;
    uint32_t sign_count = 0;
    uint8_t auth_flags;

    ctap2_get_assertion_clear_cursor();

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

    memset(&sel, 0, sizeof(sel));
    allow_rc = find_allowlist_cred(&ctx, master_key, rp_id_hash, &sel, &found, &had_list);
    if (allow_rc != CTAP2_OK) {
        return reply_status(resp, resp_len, (uint8_t)allow_rc);
    }

    QCBORDecode_ExitMap(&ctx);
    (void)QCBORDecode_Finish(&ctx);

    if (had_list) {
        if (!found) {
            return reply_status(resp, resp_len, CTAP2_ERR_NO_CREDENTIALS);
        }
    } else {
        int slot = -1;
        resident_credential_t entry;
        uint8_t resident_priv[32];

        if (resident_find_by_rp(master_key, rp_id_hash, 0, &slot, &entry, resident_priv) !=
            RESIDENT_OK) {
            return reply_status(resp, resp_len, CTAP2_ERR_NO_CREDENTIALS);
        }
        memset(&sel, 0, sizeof(sel));
        memcpy(sel.cred_id, entry.cred_id, RESIDENT_CRED_ID_LEN);
        sel.cred_id_len = RESIDENT_CRED_ID_LEN;
        memcpy(sel.priv, resident_priv, sizeof(sel.priv));
        memcpy(sel.pub, entry.public_key, sizeof(sel.pub));
        sel.resident_slot = slot;
        sel.resident = entry;
        memset(resident_priv, 0, sizeof(resident_priv));
        resident_count = resident_count_by_rp(rp_id_hash);
        if (resident_count < 1) {
            resident_count = 1;
        }
    }

    ctaphid_keepalive_arm(CTAPHID_KEEPALIVE_STATUS_UPNEEDED);
    if (!up_wait_for_present(CTAP2_UP_TIMEOUT_MS)) {
        ctaphid_keepalive_disarm();
        return reply_status(resp, resp_len, CTAP2_ERR_USER_ACTION_TIMEOUT);
    }
    ctaphid_keepalive_disarm();

    if (sel.resident_slot >= 0) {
        if (resident_increment_counter(sel.resident_slot, &sign_count) != RESIDENT_OK) {
            return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
        }
    } else {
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
    }

    auth_flags = (uint8_t)(FLAG_UP | (pin_verified ? FLAG_UV : 0));
    size_t number_of_credentials =
        (!had_list && sel.resident_slot >= 0 && resident_count > 1) ? (size_t)resident_count : 0;
    if (encode_assertion_response(&sel, rp_id_hash, (const uint8_t *)cdh.ptr, auth_flags,
                                  sign_count, number_of_credentials, resp, resp_len) != 0) {
        return 0;
    }
    if (number_of_credentials > 1) {
        s_cursor.active = 1;
        memcpy(s_cursor.rp_id_hash, rp_id_hash, sizeof(s_cursor.rp_id_hash));
        memcpy(s_cursor.client_data_hash, cdh.ptr, sizeof(s_cursor.client_data_hash));
        s_cursor.flags = auth_flags;
        s_cursor.next_slot = sel.resident_slot + 1;
    }
    return 0;
}

int ctap2_get_next_assertion(const uint8_t *params, size_t params_len, uint8_t *resp,
                             size_t *resp_len)
{
    uint8_t master_key[PROVISION_MASTER_KEY_LEN];
    selected_cred_t sel;
    resident_credential_t entry;
    uint8_t priv[32];
    uint32_t sign_count = 0;
    int slot = -1;

    (void)params;
    (void)params_len;

    if (!s_cursor.active) {
        return reply_status(resp, resp_len, CTAP2_ERR_NOT_ALLOWED);
    }
    if (provision_get_master_key(master_key) != PROVISION_OK) {
        ctap2_get_assertion_clear_cursor();
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }
    if (resident_find_by_rp(master_key, s_cursor.rp_id_hash, s_cursor.next_slot, &slot, &entry,
                            priv) != RESIDENT_OK) {
        ctap2_get_assertion_clear_cursor();
        return reply_status(resp, resp_len, CTAP2_ERR_NO_CREDENTIALS);
    }
    if (resident_increment_counter(slot, &sign_count) != RESIDENT_OK) {
        ctap2_get_assertion_clear_cursor();
        return reply_status(resp, resp_len, CTAP1_ERR_INVALID_COMMAND);
    }

    memset(&sel, 0, sizeof(sel));
    memcpy(sel.cred_id, entry.cred_id, RESIDENT_CRED_ID_LEN);
    sel.cred_id_len = RESIDENT_CRED_ID_LEN;
    memcpy(sel.priv, priv, sizeof(sel.priv));
    memcpy(sel.pub, entry.public_key, sizeof(sel.pub));
    sel.resident_slot = slot;
    sel.resident = entry;
    memset(priv, 0, sizeof(priv));

    if (encode_assertion_response(&sel, s_cursor.rp_id_hash, s_cursor.client_data_hash,
                                  s_cursor.flags, sign_count, 0, resp, resp_len) != 0) {
        ctap2_get_assertion_clear_cursor();
        return 0;
    }
    s_cursor.next_slot = slot + 1;
    return 0;
}
