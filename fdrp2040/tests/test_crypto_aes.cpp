#include "catch.hpp"
#include "crypto/crypto_hal.h"

#include <cstring>

TEST_CASE("test_crypto_aes256_cbc_roundtrip", "[crypto]")
{
    uint8_t key[32];
    uint8_t iv[16];
    uint8_t plain[32];
    uint8_t cipher[32];
    uint8_t recovered[32];

    for (size_t i = 0; i < sizeof(key); i++) {
        key[i] = (uint8_t)(0x10u + i);
    }
    for (size_t i = 0; i < sizeof(iv); i++) {
        iv[i] = (uint8_t)(0xA0u + i);
    }
    for (size_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t)(0x30u + (i & 0x0fu));
    }

    REQUIRE(crypto_aes256_cbc_encrypt(key, iv, plain, sizeof(plain), cipher) == 0);
    REQUIRE(std::memcmp(cipher, plain, sizeof(plain)) != 0);

    REQUIRE(crypto_aes256_cbc_decrypt(key, iv, cipher, sizeof(cipher), recovered) == 0);
    REQUIRE(std::memcmp(recovered, plain, sizeof(plain)) == 0);

    /* Length must be a multiple of 16. */
    REQUIRE(crypto_aes256_cbc_encrypt(key, iv, plain, 15, cipher) != 0);
}
