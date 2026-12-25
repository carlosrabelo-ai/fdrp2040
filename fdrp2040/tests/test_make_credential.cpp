#include "catch.hpp"
#include "cred/resident.h"
#include "ctap2/cbor_helpers.h"
#include "ctap2/ctap2.h"
#include "ctap2/provision.h"
#include "crypto/crypto_hal.h"
#include "ctaphid/ctaphid.h"
#include "flash/flash_kv.h"
#include "qcbor/qcbor_spiffy_decode.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> build_make_credential_request(bool rk, const uint8_t user_id[4])
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;
    const uint8_t cdh[32] = {0};

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);

    cbor_encoder_add_bytes_to_map(&enc, 0x01, cdh, sizeof(cdh));

    cbor_encoder_open_map_in_map(&enc, 0x02);
    cbor_encoder_add_text_to_map_sz(&enc, "id", "example.com");
    cbor_encoder_add_text_to_map_sz(&enc, "name", "Example");
    cbor_encoder_close_map(&enc);

    cbor_encoder_open_map_in_map(&enc, 0x03);
    cbor_encoder_add_bytes_to_map_sz(&enc, "id", user_id, 4);
    cbor_encoder_add_text_to_map_sz(&enc, "name", "user");
    cbor_encoder_add_text_to_map_sz(&enc, "displayName", "Test User");
    cbor_encoder_close_map(&enc);

    cbor_encoder_open_array_in_map(&enc, 0x04);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_text_to_map_sz(&enc, "type", "public-key");
    cbor_encoder_add_int_to_map_sz(&enc, "alg", -7);
    cbor_encoder_close_map(&enc);
    cbor_encoder_close_array(&enc);

    cbor_encoder_open_map_in_map(&enc, 0x07);
    cbor_encoder_add_bool_to_map_sz(&enc, "rk", rk);
    cbor_encoder_close_map(&enc);

    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_MAKE_CREDENTIAL);
    req.insert(req.end(), params, params + params_len);
    return req;
}

std::vector<uint8_t> build_get_assertion_request_rpid_only(void)
{
    uint8_t params[CTAPHID_MAX_MESSAGE];
    cbor_encoder_t enc;
    size_t params_len = 0;
    const uint8_t cdh[32] = {1};

    REQUIRE(cbor_encoder_init(&enc, params, sizeof(params)) == CBOR_HELPER_OK);
    cbor_encoder_open_map(&enc);
    cbor_encoder_add_text_to_map(&enc, 0x01, "example.com");
    cbor_encoder_add_bytes_to_map(&enc, 0x02, cdh, sizeof(cdh));
    cbor_encoder_close_map(&enc);
    REQUIRE(cbor_encoder_finish(&enc, &params_len) == CBOR_HELPER_OK);

    std::vector<uint8_t> req;
    req.push_back(CTAP2_CMD_GET_ASSERTION);
    req.insert(req.end(), params, params + params_len);
    return req;
}

std::vector<uint8_t> extract_auth_data(const uint8_t *resp, size_t resp_len)
{
    cbor_decoder_t dec;
    const uint8_t *bytes = nullptr;
    size_t bytes_len = 0;

    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_bytes_in_map(&dec, 0x02, &bytes, &bytes_len) == CBOR_HELPER_OK);
    std::vector<uint8_t> auth_data(bytes, bytes + bytes_len);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return auth_data;
}

std::vector<uint8_t> extract_credential_id(const uint8_t *resp, size_t resp_len)
{
    QCBORDecodeContext ctx;
    UsefulBufC encoded = {resp + 1, resp_len - 1};
    UsefulBufC id;

    REQUIRE(resp[0] == CTAP2_OK);
    QCBORDecode_Init(&ctx, encoded, QCBOR_DECODE_MODE_NORMAL);
    QCBORDecode_EnterMap(&ctx, NULL);
    QCBORDecode_EnterMapFromMapN(&ctx, 0x01);
    REQUIRE(QCBORDecode_GetError(&ctx) == QCBOR_SUCCESS);
    QCBORDecode_GetByteStringInMapSZ(&ctx, "id", &id);
    REQUIRE(QCBORDecode_GetError(&ctx) == QCBOR_SUCCESS);
    std::vector<uint8_t> out((const uint8_t *)id.ptr, (const uint8_t *)id.ptr + id.len);
    QCBORDecode_ExitMap(&ctx);
    QCBORDecode_ExitMap(&ctx);
    REQUIRE(QCBORDecode_Finish(&ctx) == QCBOR_SUCCESS);
    return out;
}

uint64_t extract_number_of_credentials(const uint8_t *resp, size_t resp_len)
{
    cbor_decoder_t dec;
    uint64_t count = 0;

    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(cbor_decoder_init(&dec, resp + 1, resp_len - 1) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_enter_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_get_uint_in_map(&dec, 0x05, &count) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_exit_map(&dec) == CBOR_HELPER_OK);
    REQUIRE(cbor_decoder_finish(&dec) == CBOR_HELPER_OK);
    return count;
}

} // namespace

TEST_CASE("test_rk_slot_alloc", "[ctap2][resident]")
{
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len;
    uint8_t master_key[PROVISION_MASTER_KEY_LEN];
    uint8_t rp_id_hash[32];
    const char *rp_id = "example.com";
    const uint8_t expected_user_id[4] = {0x01, 0x02, 0x03, 0x04};

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);

    std::vector<uint8_t> req =
        build_make_credential_request(true, expected_user_id);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);

    std::vector<uint8_t> auth_data = extract_auth_data(resp, resp_len);
    REQUIRE(auth_data.size() >= 55 + RESIDENT_CRED_ID_LEN);
    REQUIRE((auth_data[32] & 0x40) != 0);
    REQUIRE(((auth_data[53] << 8) | auth_data[54]) == RESIDENT_CRED_ID_LEN);

    std::vector<uint8_t> cred_id(auth_data.begin() + 55,
                                 auth_data.begin() + 55 + RESIDENT_CRED_ID_LEN);
    REQUIRE(provision_get_master_key(master_key) == PROVISION_OK);
    REQUIRE(crypto_sha256(reinterpret_cast<const uint8_t *>(rp_id), std::strlen(rp_id),
                          rp_id_hash) == 0);

    int slot = -1;
    resident_credential_t entry;
    uint8_t priv[32];
    REQUIRE(resident_find_by_cred_id(master_key, rp_id_hash, cred_id.data(), cred_id.size(), &slot,
                                     &entry, priv) == RESIDENT_OK);
    REQUIRE(slot == 0);
    REQUIRE(entry.user_id_len == sizeof(expected_user_id));
    REQUIRE(std::memcmp(entry.user_id, expected_user_id, sizeof(expected_user_id)) == 0);
    REQUIRE(std::string(entry.user_name) == "user");
    REQUIRE(std::string(entry.user_display_name) == "Test User");

    for (uint32_t expected_count = 1; expected_count <= 2; expected_count++) {
        req = build_get_assertion_request_rpid_only();
        resp_len = sizeof(resp);
        REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
        REQUIRE(resp[0] == CTAP2_OK);

        auth_data = extract_auth_data(resp, resp_len);
        REQUIRE(auth_data.size() == 37);
        REQUIRE(auth_data[32] == 0x01);
        uint32_t counter = ((uint32_t)auth_data[33] << 24) | ((uint32_t)auth_data[34] << 16) |
                           ((uint32_t)auth_data[35] << 8) | (uint32_t)auth_data[36];
        REQUIRE(counter == expected_count);
    }
}

TEST_CASE("test_rk_enumeration", "[ctap2][resident]")
{
    const uint8_t user_id1[4] = {1, 2, 3, 4};
    const uint8_t user_id2[4] = {5, 6, 7, 8};
    uint8_t resp[CTAPHID_MAX_MESSAGE];
    size_t resp_len;

    crypto_init();
    REQUIRE(flash_kv_format() == FLASH_KV_OK);
    REQUIRE(provision_ensure() == PROVISION_OK);

    std::vector<uint8_t> cred_id1;
    std::vector<uint8_t> cred_id2;

    std::vector<uint8_t> req = build_make_credential_request(true, user_id1);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);
    std::vector<uint8_t> auth_data = extract_auth_data(resp, resp_len);
    REQUIRE(auth_data.size() >= 55 + RESIDENT_CRED_ID_LEN);
    REQUIRE(((auth_data[53] << 8) | auth_data[54]) == RESIDENT_CRED_ID_LEN);
    cred_id1.assign(auth_data.begin() + 55, auth_data.begin() + 55 + RESIDENT_CRED_ID_LEN);

    req = build_make_credential_request(true, user_id2);
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);
    auth_data = extract_auth_data(resp, resp_len);
    REQUIRE(auth_data.size() >= 55 + RESIDENT_CRED_ID_LEN);
    REQUIRE(((auth_data[53] << 8) | auth_data[54]) == RESIDENT_CRED_ID_LEN);
    cred_id2.assign(auth_data.begin() + 55, auth_data.begin() + 55 + RESIDENT_CRED_ID_LEN);
    REQUIRE(cred_id1 != cred_id2);

    req = build_get_assertion_request_rpid_only();
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(req.data(), req.size(), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);
    REQUIRE(extract_number_of_credentials(resp, resp_len) == 2);
    std::vector<uint8_t> first_id = extract_credential_id(resp, resp_len);
    std::vector<uint8_t> first_auth = extract_auth_data(resp, resp_len);
    REQUIRE(first_id == cred_id1);
    REQUIRE(first_auth.size() == 37);

    const uint8_t next_req[] = {CTAP2_CMD_GET_NEXT_ASSERTION};
    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(next_req, sizeof(next_req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_OK);
    std::vector<uint8_t> second_id = extract_credential_id(resp, resp_len);
    std::vector<uint8_t> second_auth = extract_auth_data(resp, resp_len);
    REQUIRE(second_id == cred_id2);
    REQUIRE(second_auth.size() == 37);
    REQUIRE(second_auth[32] == 0x01);

    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(next_req, sizeof(next_req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_NO_CREDENTIALS);

    resp_len = sizeof(resp);
    REQUIRE(ctap2_handle_cbor(next_req, sizeof(next_req), resp, &resp_len) == 0);
    REQUIRE(resp[0] == CTAP2_ERR_NOT_ALLOWED);
}
