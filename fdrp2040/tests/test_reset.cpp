#include "catch.hpp"
#include "cred/resident.h"
#include "ctap2/clientpin.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "ctaphid/ctaphid.h"
#include "crypto/crypto_hal.h"
#include "flash/flash_kv.h"

#include <cstring>

extern "C" void up_fake_set_millis(uint32_t ms);
extern "C" void up_fake_set_present(int present);

TEST_CASE("test_reset_window", "[ctap2][reset]")
{
    uint8_t master_before[PROVISION_MASTER_KEY_LEN];
    uint8_t aaguid_before[PROVISION_AAGUID_LEN];
    uint8_t master_after[PROVISION_MASTER_KEY_LEN];
    uint8_t aaguid_after[PROVISION_AAGUID_LEN];
    uint8_t pin_hash[CLIENTPIN_PIN_HASH_LEN];
    uint8_t rp_id_hash[32];
    uint8_t cred_id[RESIDENT_CRED_ID_LEN];
    uint8_t pub[64];
    uint8_t priv[32];
    const uint8_t user_id[4] = {1, 2, 3, 4};
    const uint8_t user_name[] = "user";
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len;
    const uint8_t req[] = {CTAP2_CMD_RESET};
    uint32_t sign_count = 0;

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);
    REQUIRE(clientpin_init() == CLIENTPIN_OK);
    REQUIRE(provision_get_master_key(master_before) == PROVISION_OK);
    REQUIRE(provision_get_aaguid(aaguid_before) == PROVISION_OK);
    REQUIRE(provision_set_sign_count(42) == PROVISION_OK);

    std::memset(pin_hash, 0x5A, sizeof(pin_hash));
    REQUIRE(flash_kv_set("pin_hash", pin_hash, sizeof(pin_hash)) == FLASH_KV_OK);
    REQUIRE(clientpin_is_pin_set() == 1);
    std::memset(rp_id_hash, 0x11, sizeof(rp_id_hash));
    REQUIRE(resident_store_new(master_before, rp_id_hash, user_id, sizeof(user_id), user_name,
                               sizeof(user_name) - 1u, user_name, sizeof(user_name) - 1u, cred_id,
                               pub, priv) == RESIDENT_OK);
    REQUIRE(resident_count_by_rp(rp_id_hash) == 1);

    up_fake_set_millis(10001);
    up_fake_set_present(1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req, sizeof(req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_NOT_ALLOWED);
    REQUIRE(provision_get_aaguid(aaguid_after) == PROVISION_OK);
    REQUIRE(std::memcmp(aaguid_before, aaguid_after, sizeof(aaguid_before)) == 0);

    up_fake_set_millis(5000);
    up_fake_set_present(0);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req, sizeof(req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_NOT_ALLOWED);
    REQUIRE(provision_get_aaguid(aaguid_after) == PROVISION_OK);
    REQUIRE(std::memcmp(aaguid_before, aaguid_after, sizeof(aaguid_before)) == 0);

    up_fake_set_millis(5000);
    up_fake_set_present(1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req, sizeof(req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);

    REQUIRE(provision_get_master_key(master_after) == PROVISION_OK);
    REQUIRE(provision_get_aaguid(aaguid_after) == PROVISION_OK);
    REQUIRE(std::memcmp(master_before, master_after, sizeof(master_before)) != 0);
    REQUIRE(std::memcmp(aaguid_before, aaguid_after, sizeof(aaguid_before)) != 0);
    REQUIRE(provision_get_sign_count(&sign_count) == PROVISION_OK);
    REQUIRE(sign_count == 0);
    REQUIRE(clientpin_is_pin_set() == 0);
    REQUIRE(resident_count_by_rp(rp_id_hash) == 0);
}
