#ifndef FDRP2040_CRED_CREDENTIAL_H_
#define FDRP2040_CRED_CREDENTIAL_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CRED_VERSION         0x01u
#define CRED_RP_ID_HASH_LEN  32
#define CRED_NONCE_LEN       32
#define CRED_MAC_LEN         32
#define CRED_ID_LEN          (1u + CRED_RP_ID_HASH_LEN + CRED_NONCE_LEN + CRED_MAC_LEN)

enum {
    CRED_OK = 0,
    CRED_ERR = -1,
};

/**
 * Derive a P-256 private/public key from master_key and credential material.
 *
 * Base input: HMAC-SHA256(master_key, "cred" || rpIdHash || nonce).
 * If that scalar is rejected by micro-ecc, retry with a uint32 LE counter
 * suffix: HMAC-SHA256(master_key, "cred" || rpIdHash || nonce || counter_le),
 * starting at counter 0 and incrementing until a valid scalar is found (or
 * CRED_ERR after too many attempts).
 */
int cred_derive_keypair(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                        const uint8_t nonce[32], uint8_t priv[32], uint8_t pub[64]);

/** Build the 97-byte non-resident credential ID for the given parts. */
int cred_build_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                  const uint8_t nonce[32], uint8_t cred_id[CRED_ID_LEN]);

/**
 * Verify structure + HMAC tag; optionally require rp_id_hash match when
 * expected_rp_id_hash is non-NULL.
 */
int cred_verify_id(const uint8_t master_key[32], const uint8_t *cred_id, size_t cred_id_len,
                   const uint8_t *expected_rp_id_hash);

/** Random nonce + build ID + derive keypair. */
int cred_make_nonresident(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                          uint8_t cred_id[CRED_ID_LEN], uint8_t priv[32], uint8_t pub[64]);

/** Derive keypair from a verified credential ID. */
int cred_derive_from_id(const uint8_t master_key[32], const uint8_t cred_id[CRED_ID_LEN],
                        uint8_t priv[32], uint8_t pub[64]);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CRED_CREDENTIAL_H_ */
