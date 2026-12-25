#include "catch.hpp"
#include "crypto/crypto_hal.h"

#include <cstdio>
#include <cstring>

namespace {

bool hex_eq(const uint8_t *got, const char *hex)
{
    size_t n = std::strlen(hex) / 2;
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        if (sscanf(hex + 2 * i, "%2x", &v) != 1) {
            return false;
        }
        if (got[i] != (uint8_t)v) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("test_crypto_hmac_sha256_vectors", "[crypto]")
{
    uint8_t out[32];

    /* RFC 4231 test case 1 */
    uint8_t key1[20];
    std::memset(key1, 0x0b, sizeof(key1));
    const char *data1 = "Hi There";
    REQUIRE(crypto_hmac_sha256(key1, sizeof(key1), reinterpret_cast<const uint8_t *>(data1),
                               std::strlen(data1), out) == 0);
    REQUIRE(hex_eq(out, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));

    /* RFC 4231 test case 2 */
    const char *key2 = "Jefe";
    const char *data2 = "what do ya want for nothing?";
    REQUIRE(crypto_hmac_sha256(reinterpret_cast<const uint8_t *>(key2), std::strlen(key2),
                               reinterpret_cast<const uint8_t *>(data2), std::strlen(data2),
                               out) == 0);
    REQUIRE(hex_eq(out, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
}
