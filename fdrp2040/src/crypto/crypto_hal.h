#ifndef FDRP2040_CRYPTO_HAL_H_
#define FDRP2040_CRYPTO_HAL_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void crypto_init(void);

int crypto_random(uint8_t *out, size_t len);

int crypto_sha256(const uint8_t *in, size_t in_len, uint8_t out[32]);
int crypto_hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *in, size_t in_len,
                       uint8_t out[32]);

int crypto_aes256_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
                              size_t len, uint8_t *out);
int crypto_aes256_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
                              size_t len, uint8_t *out);

int crypto_ecdsa_p256_sign(const uint8_t priv[32], const uint8_t hash[32], uint8_t sig_rs[64]);
int crypto_ecdsa_p256_verify(const uint8_t pub[64], const uint8_t hash[32],
                             const uint8_t sig_rs[64]);
int crypto_ecdh_p256(const uint8_t priv[32], const uint8_t peer_pub[64], uint8_t shared_xy[64]);
int crypto_p256_keypair(uint8_t priv[32], uint8_t pub[64]);
/* Returns 0 if priv is a usable P-256 scalar and pub is filled; -1 if invalid. */
int crypto_p256_public_from_private(const uint8_t priv[32], uint8_t pub[64]);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CRYPTO_HAL_H_ */
