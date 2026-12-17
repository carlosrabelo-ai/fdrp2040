#include "cred/credential.h"

#include "crypto/crypto_hal.h"

#include <string.h>

#define CRED_PREFIX "cred"
#define CRED_PREFIX_LEN 4
#define CRED_DERIVE_MAX_TRIES 256u

static void write_u32_le(uint8_t out[4], uint32_t v)
{
    out[0] = (uint8_t)(v & 0xffu);
    out[1] = (uint8_t)((v >> 8) & 0xffu);
    out[2] = (uint8_t)((v >> 16) & 0xffu);
    out[3] = (uint8_t)((v >> 24) & 0xffu);
}

int cred_derive_keypair(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                        const uint8_t nonce[32], uint8_t priv[32], uint8_t pub[64])
{
    uint8_t msg[CRED_PREFIX_LEN + CRED_RP_ID_HASH_LEN + CRED_NONCE_LEN + 4];
    size_t msg_len;
    uint32_t counter;

    if (master_key == NULL || rp_id_hash == NULL || nonce == NULL || priv == NULL || pub == NULL) {
        return CRED_ERR;
    }

    memcpy(msg, CRED_PREFIX, CRED_PREFIX_LEN);
    memcpy(msg + CRED_PREFIX_LEN, rp_id_hash, CRED_RP_ID_HASH_LEN);
    memcpy(msg + CRED_PREFIX_LEN + CRED_RP_ID_HASH_LEN, nonce, CRED_NONCE_LEN);
    msg_len = CRED_PREFIX_LEN + CRED_RP_ID_HASH_LEN + CRED_NONCE_LEN;

    if (crypto_hmac_sha256(master_key, 32, msg, msg_len, priv) != 0) {
        return CRED_ERR;
    }
    if (crypto_p256_public_from_private(priv, pub) == 0) {
        return CRED_OK;
    }

    /*
     * Invalid/unsupported scalar: append uint32 LE counter and re-HMAC until
     * micro-ecc accepts the private key.
     */
    for (counter = 0; counter < CRED_DERIVE_MAX_TRIES; counter++) {
        write_u32_le(msg + msg_len, counter);
        if (crypto_hmac_sha256(master_key, 32, msg, msg_len + 4u, priv) != 0) {
            return CRED_ERR;
        }
        if (crypto_p256_public_from_private(priv, pub) == 0) {
            return CRED_OK;
        }
    }

    return CRED_ERR;
}

int cred_build_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                  const uint8_t nonce[32], uint8_t cred_id[CRED_ID_LEN])
{
    uint8_t mac_input[1 + CRED_RP_ID_HASH_LEN + CRED_NONCE_LEN];

    if (master_key == NULL || rp_id_hash == NULL || nonce == NULL || cred_id == NULL) {
        return CRED_ERR;
    }

    cred_id[0] = CRED_VERSION;
    memcpy(cred_id + 1, rp_id_hash, CRED_RP_ID_HASH_LEN);
    memcpy(cred_id + 1 + CRED_RP_ID_HASH_LEN, nonce, CRED_NONCE_LEN);

    mac_input[0] = CRED_VERSION;
    memcpy(mac_input + 1, rp_id_hash, CRED_RP_ID_HASH_LEN);
    memcpy(mac_input + 1 + CRED_RP_ID_HASH_LEN, nonce, CRED_NONCE_LEN);

    if (crypto_hmac_sha256(master_key, 32, mac_input, sizeof(mac_input),
                           cred_id + 1 + CRED_RP_ID_HASH_LEN + CRED_NONCE_LEN) != 0) {
        return CRED_ERR;
    }
    return CRED_OK;
}

int cred_verify_id(const uint8_t master_key[32], const uint8_t *cred_id, size_t cred_id_len,
                   const uint8_t *expected_rp_id_hash)
{
    uint8_t expected[CRED_ID_LEN];
    const uint8_t *rp_id_hash;
    const uint8_t *nonce;

    if (master_key == NULL || cred_id == NULL || cred_id_len != CRED_ID_LEN) {
        return CRED_ERR;
    }
    if (cred_id[0] != CRED_VERSION) {
        return CRED_ERR;
    }

    rp_id_hash = cred_id + 1;
    nonce = cred_id + 1 + CRED_RP_ID_HASH_LEN;

    if (expected_rp_id_hash != NULL &&
        memcmp(rp_id_hash, expected_rp_id_hash, CRED_RP_ID_HASH_LEN) != 0) {
        return CRED_ERR;
    }

    if (cred_build_id(master_key, rp_id_hash, nonce, expected) != CRED_OK) {
        return CRED_ERR;
    }
    if (memcmp(expected, cred_id, CRED_ID_LEN) != 0) {
        return CRED_ERR;
    }
    return CRED_OK;
}

int cred_make_nonresident(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                          uint8_t cred_id[CRED_ID_LEN], uint8_t priv[32], uint8_t pub[64])
{
    uint8_t nonce[CRED_NONCE_LEN];

    if (crypto_random(nonce, sizeof(nonce)) != 0) {
        return CRED_ERR;
    }
    if (cred_build_id(master_key, rp_id_hash, nonce, cred_id) != CRED_OK) {
        return CRED_ERR;
    }
    return cred_derive_keypair(master_key, rp_id_hash, nonce, priv, pub);
}

int cred_derive_from_id(const uint8_t master_key[32], const uint8_t cred_id[CRED_ID_LEN],
                        uint8_t priv[32], uint8_t pub[64])
{
    if (cred_verify_id(master_key, cred_id, CRED_ID_LEN, NULL) != CRED_OK) {
        return CRED_ERR;
    }
    return cred_derive_keypair(master_key, cred_id + 1, cred_id + 1 + CRED_RP_ID_HASH_LEN, priv,
                               pub);
}
