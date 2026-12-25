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

uint32_t allocate_channel(void)
{
    uint8_t nonce[8] = {0xAA, 0xBB, 0xCC, 0xDD, 0x11, 0x22, 0x33, 0x44};
    uint8_t req[CTAPHID_PACKET_SIZE];
    int before = g_send_count;

    ctaphid_build_init(req, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 8, nonce, sizeof(nonce));
    ctaphid_on_hid_report_out(req);
    REQUIRE(g_send_count == before + 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
    return read_be32(view.payload + 8);
}

} // namespace

TEST_CASE("test_ctaphid_cancel_idle_ok", "[ctaphid]")
{
    g_send_count = 0;
    std::memset(g_last_report, 0, sizeof(g_last_report));

    ctaphid_init();
    ctaphid_set_send_function(capture_send);

    uint32_t cid = allocate_channel();
    int before = g_send_count;

    uint8_t req[CTAPHID_PACKET_SIZE];
    ctaphid_build_init(req, cid, CTAPHID_CANCEL, 0, NULL, 0);
    ctaphid_on_hid_report_out(req);

    REQUIRE(g_send_count == before + 1);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(g_last_report, &view) == 0);
    REQUIRE(view.is_init == 1);
    REQUIRE(view.cid == cid);
    REQUIRE(view.cmd == CTAPHID_CANCEL);
    REQUIRE(view.bcnt == 0);
    REQUIRE(view.cmd != CTAPHID_ERROR);
}
