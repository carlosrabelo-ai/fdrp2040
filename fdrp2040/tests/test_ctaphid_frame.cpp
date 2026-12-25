#include "catch.hpp"
#include "ctaphid/ctaphid.h"

#include <cstring>

TEST_CASE("test_ctaphid_init_packet_layout", "[ctaphid]")
{
    uint8_t pkt[CTAPHID_PACKET_SIZE];
    uint8_t payload[8] = {1, 2, 3, 4, 5, 6, 7, 8};

    ctaphid_build_init(pkt, 0x11223344u, CTAPHID_PING, 8, payload, sizeof(payload));

    REQUIRE(pkt[0] == 0x11);
    REQUIRE(pkt[1] == 0x22);
    REQUIRE(pkt[2] == 0x33);
    REQUIRE(pkt[3] == 0x44);
    REQUIRE(pkt[4] == (uint8_t)(CTAPHID_TYPE_INIT | CTAPHID_PING));
    REQUIRE(pkt[5] == 0x00);
    REQUIRE(pkt[6] == 0x08);
    REQUIRE(std::memcmp(&pkt[7], payload, 8) == 0);

    ctaphid_packet_view_t view;
    REQUIRE(ctaphid_parse_packet(pkt, &view) == 0);
    REQUIRE(view.is_init == 1);
    REQUIRE(view.cid == 0x11223344u);
    REQUIRE(view.cmd == CTAPHID_PING);
    REQUIRE(view.bcnt == 8);
    REQUIRE(view.payload_len == CTAPHID_INIT_PAYLOAD);
    REQUIRE(std::memcmp(view.payload, payload, 8) == 0);
}

TEST_CASE("test_ctaphid_cont_seq", "[ctaphid]")
{
    uint8_t frames[3][CTAPHID_PACKET_SIZE];
    uint8_t msg[CTAPHID_INIT_PAYLOAD + CTAPHID_CONT_PAYLOAD + 10];
    for (size_t i = 0; i < sizeof(msg); i++) {
        msg[i] = (uint8_t)(i & 0xffu);
    }

    size_t n = ctaphid_fragment(0xA1B2C3D4u, CTAPHID_PING, msg, sizeof(msg), frames, 3);
    REQUIRE(n == 3);

    ctaphid_packet_view_t v0;
    REQUIRE(ctaphid_parse_packet(frames[0], &v0) == 0);
    REQUIRE(v0.is_init == 1);
    REQUIRE(v0.bcnt == sizeof(msg));
    REQUIRE(v0.cmd == CTAPHID_PING);

    ctaphid_packet_view_t v1;
    REQUIRE(ctaphid_parse_packet(frames[1], &v1) == 0);
    REQUIRE(v1.is_init == 0);
    REQUIRE(v1.cmd == 0); /* seq */

    ctaphid_packet_view_t v2;
    REQUIRE(ctaphid_parse_packet(frames[2], &v2) == 0);
    REQUIRE(v2.is_init == 0);
    REQUIRE(v2.cmd == 1); /* seq */

    REQUIRE(std::memcmp(v0.payload, msg, CTAPHID_INIT_PAYLOAD) == 0);
    REQUIRE(std::memcmp(v1.payload, msg + CTAPHID_INIT_PAYLOAD, CTAPHID_CONT_PAYLOAD) == 0);
    REQUIRE(std::memcmp(v2.payload, msg + CTAPHID_INIT_PAYLOAD + CTAPHID_CONT_PAYLOAD, 10) == 0);
}
