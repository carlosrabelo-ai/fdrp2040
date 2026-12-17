#include "catch.hpp"
#include "ctap2/provision.h"
#include "crypto/crypto_hal.h"
#include "flash/flash_kv.h"

#include <cstring>

TEST_CASE("test_provision_persists_aaguid", "[provision]")
{
    uint8_t aaguid1[PROVISION_AAGUID_LEN];
    uint8_t aaguid2[PROVISION_AAGUID_LEN];
    uint8_t master1[PROVISION_MASTER_KEY_LEN];
    uint8_t master2[PROVISION_MASTER_KEY_LEN];
    uint32_t sign_count = 99;

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);

    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(provision_get_aaguid(aaguid1) == PROVISION_OK);
    REQUIRE(provision_get_master_key(master1) == PROVISION_OK);
    REQUIRE(provision_get_sign_count(&sign_count) == PROVISION_OK);
    REQUIRE(sign_count == 0);

    /* Simulate reboot: same fake flash contents, provision again. */
    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(provision_get_aaguid(aaguid2) == PROVISION_OK);
    REQUIRE(provision_get_master_key(master2) == PROVISION_OK);
    REQUIRE(provision_get_sign_count(&sign_count) == PROVISION_OK);

    REQUIRE(std::memcmp(aaguid1, aaguid2, PROVISION_AAGUID_LEN) == 0);
    REQUIRE(std::memcmp(master1, master2, PROVISION_MASTER_KEY_LEN) == 0);
    REQUIRE(sign_count == 0);
}
