#include "cred/resident.h"

#include "crypto/crypto_hal.h"
#include "flash/flash_kv.h"

#include <string.h>

#define OFF_RP_ID_HASH     0u
#define OFF_CRED_ID        32u
#define OFF_USER_ID_LEN    64u
#define OFF_USER_ID        65u
#define OFF_USER_NAME_LEN  97u
#define OFF_USER_NAME      98u
#define OFF_USER_DISPLAY_LEN 114u
#define OFF_USER_DISPLAY   115u
#define OFF_PUBLIC_KEY     131u
#define OFF_ENC_PRIV       195u
#define OFF_IV             227u
#define OFF_SIGN_COUNT     243u

_Static_assert(OFF_SIGN_COUNT + 4u == RESIDENT_RECORD_LEN, "resident record layout mismatch");
_Static_assert(RESIDENT_RECORD_LEN <= FLASH_KV_VALUE_MAX, "resident record must fit flash KV value");

static void write_u32_le(uint8_t out[4], uint32_t v)
{
    out[0] = (uint8_t)(v & 0xffu);
    out[1] = (uint8_t)((v >> 8) & 0xffu);
    out[2] = (uint8_t)((v >> 16) & 0xffu);
    out[3] = (uint8_t)((v >> 24) & 0xffu);
}

static uint32_t read_u32_le(const uint8_t in[4])
{
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) |
           ((uint32_t)in[3] << 24);
}

static int slot_key(int slot, char key[5])
{
    if (slot < 0 || (unsigned)slot >= RESIDENT_MAX_SLOTS) {
        return RESIDENT_ERR;
    }
    key[0] = 'r';
    key[1] = 'k';
    key[2] = '_';
    key[3] = (char)('0' + slot);
    key[4] = '\0';
    return RESIDENT_OK;
}

static int derive_wrap_key(const uint8_t master_key[32], uint8_t wrap_key[32])
{
    static const uint8_t label[] = "rk-wrap";

    return crypto_hmac_sha256(master_key, 32, label, sizeof(label) - 1u, wrap_key) == 0
               ? RESIDENT_OK
               : RESIDENT_ERR;
}

static int read_raw_slot(int slot, uint8_t raw[RESIDENT_RECORD_LEN])
{
    char key[5];
    size_t len = RESIDENT_RECORD_LEN;
    flash_kv_status_t st;

    if (slot_key(slot, key) != RESIDENT_OK) {
        return RESIDENT_ERR;
    }
    st = flash_kv_get(key, raw, &len);
    if (st == FLASH_KV_ERR_NOT_FOUND) {
        return RESIDENT_ERR_NOT_FOUND;
    }
    if (st != FLASH_KV_OK || len != RESIDENT_RECORD_LEN) {
        return RESIDENT_ERR_CORRUPT;
    }
    return RESIDENT_OK;
}

static int parse_raw_record(const uint8_t raw[RESIDENT_RECORD_LEN], resident_credential_t *entry,
                            uint8_t enc_priv[32], uint8_t iv[16])
{
    size_t user_id_len = raw[OFF_USER_ID_LEN];
    size_t user_name_len = raw[OFF_USER_NAME_LEN];
    size_t user_display_len = raw[OFF_USER_DISPLAY_LEN];

    if (user_id_len > RESIDENT_USER_ID_MAX || user_name_len > RESIDENT_USER_NAME_MAX ||
        user_display_len > RESIDENT_USER_DISPLAY_MAX) {
        return RESIDENT_ERR_CORRUPT;
    }

    memset(entry, 0, sizeof(*entry));
    memcpy(entry->rp_id_hash, raw + OFF_RP_ID_HASH, 32);
    memcpy(entry->cred_id, raw + OFF_CRED_ID, RESIDENT_CRED_ID_LEN);
    entry->user_id_len = user_id_len;
    memcpy(entry->user_id, raw + OFF_USER_ID, user_id_len);
    entry->user_name_len = user_name_len;
    memcpy(entry->user_name, raw + OFF_USER_NAME, user_name_len);
    entry->user_name[user_name_len] = '\0';
    entry->user_display_len = user_display_len;
    memcpy(entry->user_display_name, raw + OFF_USER_DISPLAY, user_display_len);
    entry->user_display_name[user_display_len] = '\0';
    memcpy(entry->public_key, raw + OFF_PUBLIC_KEY, 64);
    entry->sign_count = read_u32_le(raw + OFF_SIGN_COUNT);
    memcpy(enc_priv, raw + OFF_ENC_PRIV, 32);
    memcpy(iv, raw + OFF_IV, 16);
    return RESIDENT_OK;
}

static int decrypt_private(const uint8_t master_key[32], const uint8_t enc_priv[32],
                           const uint8_t iv[16], const uint8_t expected_pub[64],
                           uint8_t priv[32])
{
    uint8_t wrap_key[32];
    uint8_t pub[64];

    if (derive_wrap_key(master_key, wrap_key) != RESIDENT_OK) {
        return RESIDENT_ERR;
    }
    if (crypto_aes256_cbc_decrypt(wrap_key, iv, enc_priv, 32, priv) != 0) {
        return RESIDENT_ERR_CORRUPT;
    }
    if (crypto_p256_public_from_private(priv, pub) != 0 ||
        memcmp(pub, expected_pub, sizeof(pub)) != 0) {
        return RESIDENT_ERR_CORRUPT;
    }
    return RESIDENT_OK;
}

static int load_slot(const uint8_t master_key[32], int slot, resident_credential_t *entry,
                     uint8_t priv[32])
{
    uint8_t raw[RESIDENT_RECORD_LEN];
    uint8_t enc_priv[32];
    uint8_t iv[16];
    int rc;

    rc = read_raw_slot(slot, raw);
    if (rc != RESIDENT_OK) {
        return rc;
    }
    if (parse_raw_record(raw, entry, enc_priv, iv) != RESIDENT_OK) {
        return RESIDENT_ERR_CORRUPT;
    }
    return decrypt_private(master_key, enc_priv, iv, entry->public_key, priv);
}

int resident_store_new(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                       const uint8_t *user_id, size_t user_id_len, const uint8_t *user_name,
                       size_t user_name_len, const uint8_t *user_display_name,
                       size_t user_display_name_len, uint8_t cred_id_out[RESIDENT_CRED_ID_LEN],
                       uint8_t pub_out[64], uint8_t priv_out[32])
{
    uint8_t raw[RESIDENT_RECORD_LEN];
    uint8_t wrap_key[32];
    uint8_t enc_priv[32];
    uint8_t iv[16];
    uint8_t pub[64];
    uint8_t priv[32];
    char key[5];
    int slot = -1;

    if (master_key == NULL || rp_id_hash == NULL || cred_id_out == NULL || pub_out == NULL ||
        priv_out == NULL || (user_id_len > 0 && user_id == NULL) ||
        (user_name_len > 0 && user_name == NULL) ||
        (user_display_name_len > 0 && user_display_name == NULL)) {
        return RESIDENT_ERR;
    }

    for (int i = 0; (unsigned)i < RESIDENT_MAX_SLOTS; i++) {
        uint8_t probe[RESIDENT_RECORD_LEN];
        size_t len = sizeof(probe);
        flash_kv_status_t st;

        if (slot_key(i, key) != RESIDENT_OK) {
            return RESIDENT_ERR;
        }
        st = flash_kv_get(key, probe, &len);
        if (st == FLASH_KV_ERR_NOT_FOUND) {
            slot = i;
            break;
        }
        if (st != FLASH_KV_OK) {
            return RESIDENT_ERR_CORRUPT;
        }
    }
    if (slot < 0) {
        return RESIDENT_ERR_FULL;
    }

    if (crypto_random(cred_id_out, RESIDENT_CRED_ID_LEN) != 0 ||
        crypto_p256_keypair(priv, pub) != 0) {
        return RESIDENT_ERR;
    }
    if (derive_wrap_key(master_key, wrap_key) != RESIDENT_OK ||
        crypto_random(iv, sizeof(iv)) != 0 ||
        crypto_aes256_cbc_encrypt(wrap_key, iv, priv, sizeof(priv), enc_priv) != 0) {
        return RESIDENT_ERR;
    }

    if (user_id_len > RESIDENT_USER_ID_MAX) {
        user_id_len = RESIDENT_USER_ID_MAX;
    }
    if (user_name_len > RESIDENT_USER_NAME_MAX) {
        user_name_len = RESIDENT_USER_NAME_MAX;
    }
    if (user_display_name_len > RESIDENT_USER_DISPLAY_MAX) {
        user_display_name_len = RESIDENT_USER_DISPLAY_MAX;
    }

    memset(raw, 0, sizeof(raw));
    memcpy(raw + OFF_RP_ID_HASH, rp_id_hash, 32);
    memcpy(raw + OFF_CRED_ID, cred_id_out, RESIDENT_CRED_ID_LEN);
    raw[OFF_USER_ID_LEN] = (uint8_t)user_id_len;
    if (user_id_len > 0) {
        memcpy(raw + OFF_USER_ID, user_id, user_id_len);
    }
    raw[OFF_USER_NAME_LEN] = (uint8_t)user_name_len;
    if (user_name_len > 0) {
        memcpy(raw + OFF_USER_NAME, user_name, user_name_len);
    }
    raw[OFF_USER_DISPLAY_LEN] = (uint8_t)user_display_name_len;
    if (user_display_name_len > 0) {
        memcpy(raw + OFF_USER_DISPLAY, user_display_name, user_display_name_len);
    }
    memcpy(raw + OFF_PUBLIC_KEY, pub, sizeof(pub));
    memcpy(raw + OFF_ENC_PRIV, enc_priv, sizeof(enc_priv));
    memcpy(raw + OFF_IV, iv, sizeof(iv));
    write_u32_le(raw + OFF_SIGN_COUNT, 0);

    if (slot_key(slot, key) != RESIDENT_OK ||
        flash_kv_set(key, raw, sizeof(raw)) != FLASH_KV_OK) {
        return RESIDENT_ERR;
    }

    memcpy(pub_out, pub, 64);
    memcpy(priv_out, priv, 32);
    memset(priv, 0, sizeof(priv));
    return RESIDENT_OK;
}

int resident_find_by_cred_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                             const uint8_t *cred_id, size_t cred_id_len, int *slot_out,
                             resident_credential_t *entry_out, uint8_t priv_out[32])
{
    if (master_key == NULL || rp_id_hash == NULL || cred_id == NULL || cred_id_len == 0 ||
        entry_out == NULL || priv_out == NULL) {
        return RESIDENT_ERR;
    }

    for (int i = 0; (unsigned)i < RESIDENT_MAX_SLOTS; i++) {
        resident_credential_t entry;
        uint8_t priv[32];
        int rc = load_slot(master_key, i, &entry, priv);

        if (rc == RESIDENT_ERR_NOT_FOUND) {
            continue;
        }
        if (rc != RESIDENT_OK) {
            continue;
        }
        if (memcmp(entry.rp_id_hash, rp_id_hash, 32) != 0) {
            continue;
        }
        if (cred_id_len != RESIDENT_CRED_ID_LEN ||
            memcmp(entry.cred_id, cred_id, RESIDENT_CRED_ID_LEN) != 0) {
            continue;
        }
        if (slot_out != NULL) {
            *slot_out = i;
        }
        *entry_out = entry;
        memcpy(priv_out, priv, sizeof(priv));
        memset(priv, 0, sizeof(priv));
        return RESIDENT_OK;
    }
    return RESIDENT_ERR_NOT_FOUND;
}

int resident_find_by_rp(const uint8_t master_key[32], const uint8_t rp_id_hash[32], int start_slot,
                        int *slot_out, resident_credential_t *entry_out, uint8_t priv_out[32])
{
    if (master_key == NULL || rp_id_hash == NULL || entry_out == NULL || priv_out == NULL ||
        start_slot < 0) {
        return RESIDENT_ERR;
    }

    for (int i = start_slot; (unsigned)i < RESIDENT_MAX_SLOTS; i++) {
        resident_credential_t entry;
        uint8_t priv[32];
        int rc = load_slot(master_key, i, &entry, priv);

        if (rc == RESIDENT_ERR_NOT_FOUND) {
            continue;
        }
        if (rc != RESIDENT_OK) {
            continue;
        }
        if (memcmp(entry.rp_id_hash, rp_id_hash, 32) != 0) {
            continue;
        }
        if (slot_out != NULL) {
            *slot_out = i;
        }
        *entry_out = entry;
        memcpy(priv_out, priv, sizeof(priv));
        memset(priv, 0, sizeof(priv));
        return RESIDENT_OK;
    }
    return RESIDENT_ERR_NOT_FOUND;
}

int resident_count_by_rp(const uint8_t rp_id_hash[32])
{
    int count = 0;

    if (rp_id_hash == NULL) {
        return RESIDENT_ERR;
    }
    for (int i = 0; (unsigned)i < RESIDENT_MAX_SLOTS; i++) {
        uint8_t raw[RESIDENT_RECORD_LEN];

        if (read_raw_slot(i, raw) == RESIDENT_OK &&
            memcmp(raw + OFF_RP_ID_HASH, rp_id_hash, 32) == 0) {
            count++;
        }
    }
    return count;
}

int resident_increment_counter(int slot, uint32_t *new_count_out)
{
    uint8_t raw[RESIDENT_RECORD_LEN];
    char key[5];
    uint32_t count;

    if (slot < 0 || (unsigned)slot >= RESIDENT_MAX_SLOTS || new_count_out == NULL) {
        return RESIDENT_ERR;
    }
    if (slot_key(slot, key) != RESIDENT_OK || read_raw_slot(slot, raw) != RESIDENT_OK) {
        return RESIDENT_ERR;
    }
    count = read_u32_le(raw + OFF_SIGN_COUNT);
    if (count == 0xffffffffu) {
        return RESIDENT_ERR;
    }
    count++;
    write_u32_le(raw + OFF_SIGN_COUNT, count);
    if (flash_kv_set(key, raw, sizeof(raw)) != FLASH_KV_OK) {
        return RESIDENT_ERR;
    }
    *new_count_out = count;
    return RESIDENT_OK;
}
