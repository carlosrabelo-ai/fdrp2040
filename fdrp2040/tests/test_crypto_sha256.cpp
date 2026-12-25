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

TEST_CASE("test_crypto_sha256_vectors", "[crypto]")
{
    uint8_t out[32];

    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(""), 0, out) == 0);
    REQUIRE(hex_eq(out, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));

    const char *abc = "abc";
    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(abc), 3, out) == 0);
    REQUIRE(hex_eq(out, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    const char *long_msg =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(long_msg), std::strlen(long_msg),
                          out) == 0);
    REQUIRE(hex_eq(out, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
}
