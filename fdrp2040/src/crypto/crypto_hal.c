#include "crypto/crypto_hal.h"

#include <string.h>

#include "mbedtls/aes.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"

#if defined(PICO_BOARD)
#include "pico/rand.h"
#endif

void crypto_init(void)
{
    /* CSPRNG seeding is completed in a later task; SHA/HMAC need no seed. */
}

int crypto_random(uint8_t *out, size_t len)
{
    if (out == NULL || len == 0) {
        return -1;
    }
#if defined(PICO_BOARD)
    size_t i = 0;
    while (i < len) {
        uint32_t r = get_rand_32();
        size_t n = len - i;
        if (n > sizeof(r)) {
            n = sizeof(r);
        }
        memcpy(out + i, &r, n);
        i += n;
    }
    return 0;
#else
    (void)out;
    (void)len;
    return -1;
#endif
}

int crypto_sha256(const uint8_t *in, size_t in_len, uint8_t out[32])
{
    if (out == NULL || (in == NULL && in_len > 0)) {
        return -1;
    }
    if (mbedtls_sha256_ret(in, in_len, out, 0) != 0) {
        return -1;
    }
    return 0;
}

int crypto_hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *in, size_t in_len,
                       uint8_t out[32])
{
    if (out == NULL || key == NULL || (in == NULL && in_len > 0)) {
        return -1;
    }

    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (info == NULL) {
        return -1;
    }
    if (mbedtls_md_hmac(info, key, key_len, in, in_len, out) != 0) {
        return -1;
    }
    return 0;
}

int crypto_aes256_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
                              size_t len, uint8_t *out)
{
    if (key == NULL || iv == NULL || out == NULL || (in == NULL && len > 0)) {
        return -1;
    }
    if ((len % 16u) != 0u) {
        return -1;
    }

    mbedtls_aes_context ctx;
    uint8_t iv_copy[16];
    memcpy(iv_copy, iv, sizeof(iv_copy));

    mbedtls_aes_init(&ctx);
    if (mbedtls_aes_setkey_enc(&ctx, key, 256) != 0) {
        mbedtls_aes_free(&ctx);
        return -1;
    }
    int rc = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_ENCRYPT, len, iv_copy, in, out);
    mbedtls_aes_free(&ctx);
    return rc == 0 ? 0 : -1;
}

int crypto_aes256_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
                              size_t len, uint8_t *out)
{
    if (key == NULL || iv == NULL || out == NULL || (in == NULL && len > 0)) {
        return -1;
    }
    if ((len % 16u) != 0u) {
        return -1;
    }

    mbedtls_aes_context ctx;
    uint8_t iv_copy[16];
    memcpy(iv_copy, iv, sizeof(iv_copy));

    mbedtls_aes_init(&ctx);
    if (mbedtls_aes_setkey_dec(&ctx, key, 256) != 0) {
        mbedtls_aes_free(&ctx);
        return -1;
    }
    int rc = mbedtls_aes_crypt_cbc(&ctx, MBEDTLS_AES_DECRYPT, len, iv_copy, in, out);
    mbedtls_aes_free(&ctx);
    return rc == 0 ? 0 : -1;
}

int crypto_ecdsa_p256_sign(const uint8_t priv[32], const uint8_t hash[32], uint8_t sig_rs[64])
{
    (void)priv;
    (void)hash;
    (void)sig_rs;
    return -1;
}

int crypto_ecdsa_p256_verify(const uint8_t pub[64], const uint8_t hash[32],
                             const uint8_t sig_rs[64])
{
    (void)pub;
    (void)hash;
    (void)sig_rs;
    return -1;
}

int crypto_ecdh_p256(const uint8_t priv[32], const uint8_t peer_pub[64], uint8_t shared_xy[64])
{
    (void)priv;
    (void)peer_pub;
    (void)shared_xy;
    return -1;
}

int crypto_p256_keypair(uint8_t priv[32], uint8_t pub[64])
{
    (void)priv;
    (void)pub;
    return -1;
}
