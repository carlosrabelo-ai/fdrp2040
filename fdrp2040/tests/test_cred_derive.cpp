#include "catch.hpp"
#include "cred/credential.h"
#include "crypto/crypto_hal.h"

#include <cstring>

TEST_CASE("test_cred_derive_deterministic", "[cred]")
{
    crypto_init();

    const uint8_t master_key[32] = {
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e,
        0x1f, 0x20,
    };
    const uint8_t rp_id_hash[32] = {
        0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
        0x99, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xa0, 0xb0, 0xc0, 0xd0, 0xe0,
        0xf0, 0x01,
    };
    const uint8_t nonce[32] = {
        0xde, 0xad, 0xbe, 0xef, 0xca, 0xfe, 0xba, 0xbe, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
        0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15,
        0x16, 0x17,
    };

    uint8_t id1[CRED_ID_LEN];
    uint8_t id2[CRED_ID_LEN];
    uint8_t priv1[32];
    uint8_t priv2[32];
    uint8_t pub1[64];
    uint8_t pub2[64];

    REQUIRE(cred_build_id(master_key, rp_id_hash, nonce, id1) == CRED_OK);
    REQUIRE(cred_build_id(master_key, rp_id_hash, nonce, id2) == CRED_OK);
    REQUIRE(std::memcmp(id1, id2, CRED_ID_LEN) == 0);
    REQUIRE(id1[0] == CRED_VERSION);
    REQUIRE(std::memcmp(id1 + 1, rp_id_hash, 32) == 0);
    REQUIRE(std::memcmp(id1 + 33, nonce, 32) == 0);

    REQUIRE(cred_derive_keypair(master_key, rp_id_hash, nonce, priv1, pub1) == CRED_OK);
    REQUIRE(cred_derive_keypair(master_key, rp_id_hash, nonce, priv2, pub2) == CRED_OK);
    REQUIRE(std::memcmp(priv1, priv2, 32) == 0);
    REQUIRE(std::memcmp(pub1, pub2, 64) == 0);

    REQUIRE(cred_verify_id(master_key, id1, CRED_ID_LEN, rp_id_hash) == CRED_OK);
    REQUIRE(cred_verify_id(master_key, id1, CRED_ID_LEN, NULL) == CRED_OK);

    uint8_t wrong_rp[32];
    std::memset(wrong_rp, 0x55, sizeof(wrong_rp));
    REQUIRE(cred_verify_id(master_key, id1, CRED_ID_LEN, wrong_rp) == CRED_ERR);

    uint8_t bad_key[32];
    std::memset(bad_key, 0x42, sizeof(bad_key));
    REQUIRE(cred_verify_id(bad_key, id1, CRED_ID_LEN, rp_id_hash) == CRED_ERR);

    uint8_t priv_from_id[32];
    uint8_t pub_from_id[64];
    REQUIRE(cred_derive_from_id(master_key, id1, priv_from_id, pub_from_id) == CRED_OK);
    REQUIRE(std::memcmp(priv_from_id, priv1, 32) == 0);
    REQUIRE(std::memcmp(pub_from_id, pub1, 64) == 0);

    uint8_t hash[32];
    const char *msg = "cred derive vector";
    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(msg), std::strlen(msg), hash) == 0);
    uint8_t sig[64];
    REQUIRE(crypto_ecdsa_p256_sign(priv1, hash, sig) == 0);
    REQUIRE(crypto_ecdsa_p256_verify(pub1, hash, sig) == 0);
}
