#include "catch.hpp"
#include "ctaphid/ctaphid.h"

#include <cstring>
#include <vector>

namespace {

std::vector<std::vector<uint8_t>> g_sent;

void capture_send(const uint8_t report[CTAPHID_PACKET_SIZE])
{
    g_sent.emplace_back(report, report + CTAPHID_PACKET_SIZE);
}

uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

uint32_t allocate_channel(void)
{
    uint8_t nonce[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t req[CTAPHID_PACKET_SIZE];
    size_t before = g_sent.size();

    ctaphid_build_init(req, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 8, nonce, sizeof(nonce));
    ctaphid_on_hid_report_out(req);
    REQUIRE(g_sent.size() == before + 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_sent.back().data(), &view) == 0);
    REQUIRE(view.cmd == CTAPHID_INIT);
    REQUIRE(view.bcnt == 17);
    return read_be32(view.payload + 8);
}

} // namespace

TEST_CASE("test_ctaphid_ping_reassembly", "[ctaphid]")
{
    g_sent.clear();
    ctaphid_init();
    ctaphid_set_send_function(capture_send);

    uint32_t cid = allocate_channel();
    REQUIRE(cid != 0u);
    REQUIRE(cid != CTAPHID_BROADCAST_CID);

    /* Payload larger than one INIT frame so CONT is required. */
    uint8_t payload[CTAPHID_INIT_PAYLOAD + 20];
    for (size_t i = 0; i < sizeof(payload); i++) {
        payload[i] = (uint8_t)(0xA0u + (i & 0x1fu));
    }

    uint8_t frames[2][CTAPHID_PACKET_SIZE];
    size_t n = ctaphid_fragment(cid, CTAPHID_PING, payload, sizeof(payload), frames, 2);
    REQUIRE(n == 2);

    size_t before = g_sent.size();
    ctaphid_on_hid_report_out(frames[0]);
    REQUIRE(g_sent.size() == before); /* incomplete until CONT */
    ctaphid_on_hid_report_out(frames[1]);
    REQUIRE(g_sent.size() == before + 2); /* INIT + CONT echo */

    ctaphid_packet_view_t v0;
    REQUIRE(ctaphid_parse_packet(g_sent[before].data(), &v0) == 0);
    REQUIRE(v0.is_init == 1);
    REQUIRE(v0.cid == cid);
    REQUIRE(v0.cmd == CTAPHID_PING);
    REQUIRE(v0.bcnt == sizeof(payload));
    REQUIRE(std::memcmp(v0.payload, payload, CTAPHID_INIT_PAYLOAD) == 0);

    ctaphid_packet_view_t v1;
    REQUIRE(ctaphid_parse_packet(g_sent[before + 1].data(), &v1) == 0);
    REQUIRE(v1.is_init == 0);
    REQUIRE(v1.cid == cid);
    REQUIRE(v1.cmd == 0); /* seq */
    REQUIRE(std::memcmp(v1.payload, payload + CTAPHID_INIT_PAYLOAD, 20) == 0);
}
