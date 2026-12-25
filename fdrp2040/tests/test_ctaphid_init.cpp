#include "catch.hpp"
#include "ctaphid/ctaphid.h"

#include <cstring>

namespace {

uint8_t g_last_report[CTAPHID_PACKET_SIZE];
int g_send_count;

void capture_send(const uint8_t report[CTAPHID_PACKET_SIZE])
{
    std::memcpy(g_last_report, report, CTAPHID_PACKET_SIZE);
    g_send_count++;
}

uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

} // namespace

TEST_CASE("test_ctaphid_init_allocates_cid", "[ctaphid]")
{
    uint8_t nonce[8] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80};
    uint8_t req[CTAPHID_PACKET_SIZE];

    g_send_count = 0;
    std::memset(g_last_report, 0, sizeof(g_last_report));

    ctaphid_init();
    ctaphid_set_send_function(capture_send);
    ctaphid_build_init(req, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 8, nonce, sizeof(nonce));
    ctaphid_on_hid_report_out(req);

    REQUIRE(g_send_count == 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
    REQUIRE(view.is_init == 1);
    REQUIRE(view.cid == CTAPHID_BROADCAST_CID);
    REQUIRE(view.cmd == CTAPHID_INIT);
    REQUIRE(view.bcnt == 17);
    REQUIRE(std::memcmp(view.payload, nonce, 8) == 0);

    uint32_t allocated = read_be32(view.payload + 8);
    REQUIRE(allocated != 0u);
    REQUIRE(allocated != CTAPHID_BROADCAST_CID);
    REQUIRE(view.payload[12] == CTAPHID_PROTOCOL_VERSION);
    REQUIRE(view.payload[13] == CTAPHID_DEVICE_VERSION_MAJOR);
    REQUIRE(view.payload[14] == CTAPHID_DEVICE_VERSION_MINOR);
    REQUIRE(view.payload[15] == CTAPHID_DEVICE_VERSION_BUILD);
    REQUIRE(view.payload[16] ==
            (uint8_t)(CTAPHID_CAPABILITY_WINK | CTAPHID_CAPABILITY_CBOR));
}

TEST_CASE("test_ctaphid_init_recycles_idle_cid", "[ctaphid]")
{
    uint8_t nonce[8] = {0};
    uint8_t req[CTAPHID_PACKET_SIZE];
    uint32_t cids[CTAPHID_MAX_CHANNELS];

    g_send_count = 0;
    std::memset(g_last_report, 0, sizeof(g_last_report));

    ctaphid_init();
    ctaphid_set_send_function(capture_send);

    for (int i = 0; i < CTAPHID_MAX_CHANNELS; i++) {
        nonce[0] = (uint8_t)i;
        ctaphid_build_init(req, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 8, nonce, sizeof(nonce));
        ctaphid_on_hid_report_out(req);

        REQUIRE(g_send_count == i + 1);
        ctaphid_packet_view_t view;
        REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
        REQUIRE(view.cmd == CTAPHID_INIT);
        REQUIRE(view.bcnt == 17);
        REQUIRE(std::memcmp(view.payload, nonce, 8) == 0);

        cids[i] = read_be32(view.payload + 8);
        REQUIRE(cids[i] != 0u);
        REQUIRE(cids[i] != CTAPHID_BROADCAST_CID);
        for (int j = 0; j < i; j++) {
            REQUIRE(cids[j] != cids[i]);
        }
    }

    nonce[0] = 0xEE;
    ctaphid_build_init(req, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 8, nonce, sizeof(nonce));
    ctaphid_on_hid_report_out(req);
    REQUIRE(g_send_count == CTAPHID_MAX_CHANNELS + 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
    REQUIRE(view.cmd == CTAPHID_INIT);
    REQUIRE(view.bcnt == 17);
    REQUIRE(std::memcmp(view.payload, nonce, 8) == 0);
    uint32_t recycled = read_be32(view.payload + 8);
    REQUIRE(recycled != 0u);
    REQUIRE(recycled != CTAPHID_BROADCAST_CID);

    /* The least-recently-used channel (first allocated) was evicted. */
    int before = g_send_count;
    ctaphid_build_init(req, cids[0], CTAPHID_PING, 0, NULL, 0);
    ctaphid_on_hid_report_out(req);
    REQUIRE(g_send_count == before + 1);
    REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
    REQUIRE(view.cmd == CTAPHID_ERROR);
    REQUIRE(view.bcnt == 1);
    REQUIRE(view.payload[0] == CTAPHID_ERR_INVALID_CHANNEL);

    /* The newly allocated channel responds normally. */
    before = g_send_count;
    ctaphid_build_init(req, recycled, CTAPHID_PING, 0, NULL, 0);
    ctaphid_on_hid_report_out(req);
    REQUIRE(g_send_count == before + 1);
    REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
    REQUIRE(view.cmd == CTAPHID_PING);
    REQUIRE(view.bcnt == 0);
}
