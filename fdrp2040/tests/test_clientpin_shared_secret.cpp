#include "catch.hpp"
#include "ctap2/clientpin.h"
#include "crypto/crypto_hal.h"

#include <cstring>

TEST_CASE("clientpin protocol 1 shared secret key lengths", "[clientpin]")
{
    crypto_init();
    REQUIRE(clientpin_init() == CLIENTPIN_OK);

    uint8_t auth_pub[64];
    REQUIRE(clientpin_get_agreement_public(auth_pub) == CLIENTPIN_OK);

    uint8_t platform_priv[32];
    uint8_t platform_pub[64];
    REQUIRE(crypto_p256_keypair(platform_priv, platform_pub) == 0);

    uint8_t shared1[CLIENTPIN_SHARED_SECRET_LEN];
    uint8_t aes1[CLIENTPIN_AES_KEY_LEN];
    uint8_t hmac1[CLIENTPIN_HMAC_KEY_LEN];
    REQUIRE(clientpin_derive_shared_secret(platform_pub, shared1, aes1, hmac1) == CLIENTPIN_OK);

    REQUIRE(sizeof(shared1) == 32);
    REQUIRE(sizeof(aes1) == 32);
    REQUIRE(sizeof(hmac1) == 32);
    REQUIRE(std::memcmp(aes1, shared1, 32) == 0);
    REQUIRE(std::memcmp(hmac1, shared1, 32) == 0);

    /* Platform-side: ECDH with authenticator public, same KDF. */
    uint8_t ecdh_xy[64];
    uint8_t shared2[32];
    REQUIRE(crypto_ecdh_p256(platform_priv, auth_pub, ecdh_xy) == 0);
    REQUIRE(crypto_sha256(ecdh_xy, 32, shared2) == 0);
    REQUIRE(std::memcmp(shared1, shared2, 32) == 0);

    /* Non-zero material (vanishingly unlikely for a random key agreement). */
    int nonzero = 0;
    for (size_t i = 0; i < 32; i++) {
        if (shared1[i] != 0) {
            nonzero = 1;
            break;
        }
    }
    REQUIRE(nonzero == 1);
}
