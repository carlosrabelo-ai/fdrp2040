#include "catch.hpp"
#include "ctaphid/ctaphid.h"

#include <cstring>
#include <vector>

namespace {

std::vector<std::vector<uint8_t>> g_sent;
uint32_t g_now_ms;

void capture_send(const uint8_t report[CTAPHID_PACKET_SIZE])
{
    g_sent.emplace_back(report, report + CTAPHID_PACKET_SIZE);
}

uint32_t fake_millis(void)
{
    return g_now_ms;
}

uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

uint32_t allocate_channel(void)
{
    uint8_t nonce[8] = {9, 8, 7, 6, 5, 4, 3, 2};
    uint8_t req[CTAPHID_PACKET_SIZE];
    size_t before = g_sent.size();

    ctaphid_build_init(req, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 8, nonce, sizeof(nonce));
    ctaphid_on_hid_report_out(req);
    REQUIRE(g_sent.size() == before + 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_sent.back().data(), &view) == 0);
    return read_be32(view.payload + 8);
}

} // namespace

TEST_CASE("test_ctaphid_keepalive_interval", "[ctaphid]")
{
    g_sent.clear();
    g_now_ms = 1000;

    ctaphid_init();
    ctaphid_set_send_function(capture_send);
    ctaphid_set_millis_function(fake_millis);

    uint32_t cid = allocate_channel();
    size_t after_init = g_sent.size();

    ctaphid_keepalive_arm(CTAPHID_KEEPALIVE_STATUS_PROCESSING);
    ctaphid_task();
    REQUIRE(g_sent.size() == after_init); /* not yet due */

    g_now_ms += CTAPHID_KEEPALIVE_MS - 1;
    ctaphid_task();
    REQUIRE(g_sent.size() == after_init);

    g_now_ms += 1;
    ctaphid_task();
    REQUIRE(g_sent.size() == after_init + 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_sent.back().data(), &view) == 0);
    REQUIRE(view.is_init == 1);
    REQUIRE(view.cid == cid);
    REQUIRE(view.cmd == CTAPHID_KEEPALIVE);
    REQUIRE(view.bcnt == 1);
    REQUIRE(view.payload[0] == CTAPHID_KEEPALIVE_STATUS_PROCESSING);

    g_now_ms += CTAPHID_KEEPALIVE_MS;
    ctaphid_task();
    REQUIRE(g_sent.size() == after_init + 2);

    ctaphid_keepalive_disarm();
    g_now_ms += CTAPHID_KEEPALIVE_MS;
    ctaphid_task();
    REQUIRE(g_sent.size() == after_init + 2);
}
