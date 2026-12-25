#include "catch.hpp"
#include "crypto/crypto_hal.h"

#include <cstring>

TEST_CASE("test_crypto_p256_sign_verify", "[crypto]")
{
    crypto_init();

    uint8_t priv[32];
    uint8_t pub[64];
    REQUIRE(crypto_p256_keypair(priv, pub) == 0);

    uint8_t hash[32];
    const char *msg = "fdrp2040 p256 vector";
    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(msg), std::strlen(msg), hash) == 0);

    uint8_t sig[64];
    REQUIRE(crypto_ecdsa_p256_sign(priv, hash, sig) == 0);
    REQUIRE(crypto_ecdsa_p256_verify(pub, hash, sig) == 0);

    /* Tampered hash must fail verification. */
    hash[0] ^= 0x01u;
    REQUIRE(crypto_ecdsa_p256_verify(pub, hash, sig) != 0);

    /* ECDH: two parties derive the same X coordinate. */
    uint8_t priv2[32];
    uint8_t pub2[64];
    REQUIRE(crypto_p256_keypair(priv2, pub2) == 0);

    uint8_t shared1[64];
    uint8_t shared2[64];
    REQUIRE(crypto_ecdh_p256(priv, pub2, shared1) == 0);
    REQUIRE(crypto_ecdh_p256(priv2, pub, shared2) == 0);
    REQUIRE(std::memcmp(shared1, shared2, 32) == 0);

    uint8_t rnd[16];
    REQUIRE(crypto_random(rnd, sizeof(rnd)) == 0);
}
