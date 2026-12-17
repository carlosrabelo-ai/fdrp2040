#include "ctaphid/ctaphid.h"

#include <string.h>

static uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

static uint16_t read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void write_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xffu);
    p[1] = (uint8_t)(v & 0xffu);
}

int ctaphid_parse_packet(const uint8_t pkt[CTAPHID_PACKET_SIZE], ctaphid_packet_view_t *out)
{
    if (pkt == NULL || out == NULL) {
        return -1;
    }

    memset(out, 0, sizeof(*out));
    out->cid = read_be32(pkt);

    if ((pkt[4] & CTAPHID_TYPE_INIT) != 0) {
        out->is_init = 1;
        out->cmd = (uint8_t)(pkt[4] & 0x7fu);
        out->bcnt = read_be16(&pkt[5]);
        out->payload = &pkt[7];
        out->payload_len = CTAPHID_INIT_PAYLOAD;
        return 0;
    }

    if (pkt[4] > 0x7f) {
        return -1;
    }

    out->is_init = 0;
    out->cmd = pkt[4]; /* sequence number */
    out->bcnt = 0;
    out->payload = &pkt[5];
    out->payload_len = CTAPHID_CONT_PAYLOAD;
    return 0;
}

void ctaphid_build_init(uint8_t pkt[CTAPHID_PACKET_SIZE], uint32_t cid, uint8_t cmd,
                        uint16_t bcnt, const uint8_t *payload, size_t payload_len)
{
    memset(pkt, 0, CTAPHID_PACKET_SIZE);
    write_be32(pkt, cid);
    pkt[4] = (uint8_t)(CTAPHID_TYPE_INIT | (cmd & 0x7fu));
    write_be16(&pkt[5], bcnt);

    if (payload != NULL && payload_len > 0) {
        size_t n = payload_len;
        if (n > CTAPHID_INIT_PAYLOAD) {
            n = CTAPHID_INIT_PAYLOAD;
        }
        memcpy(&pkt[7], payload, n);
    }
}

void ctaphid_build_cont(uint8_t pkt[CTAPHID_PACKET_SIZE], uint32_t cid, uint8_t seq,
                        const uint8_t *payload, size_t payload_len)
{
    memset(pkt, 0, CTAPHID_PACKET_SIZE);
    write_be32(pkt, cid);
    pkt[4] = (uint8_t)(seq & 0x7fu);

    if (payload != NULL && payload_len > 0) {
        size_t n = payload_len;
        if (n > CTAPHID_CONT_PAYLOAD) {
            n = CTAPHID_CONT_PAYLOAD;
        }
        memcpy(&pkt[5], payload, n);
    }
}

size_t ctaphid_fragment(uint32_t cid, uint8_t cmd, const uint8_t *msg, size_t msg_len,
                        uint8_t out[][CTAPHID_PACKET_SIZE], size_t out_cap)
{
    if (out == NULL || out_cap == 0 || msg_len > CTAPHID_MAX_MESSAGE) {
        return 0;
    }
    if (msg_len > 0 && msg == NULL) {
        return 0;
    }

    size_t offset = 0;
    size_t packets = 0;
    size_t first = msg_len < CTAPHID_INIT_PAYLOAD ? msg_len : CTAPHID_INIT_PAYLOAD;

    ctaphid_build_init(out[packets], cid, cmd, (uint16_t)msg_len, msg, first);
    packets++;
    offset = first;

    uint8_t seq = 0;
    while (offset < msg_len) {
        if (packets >= out_cap) {
            return 0;
        }
        size_t remain = msg_len - offset;
        size_t n = remain < CTAPHID_CONT_PAYLOAD ? remain : CTAPHID_CONT_PAYLOAD;
        ctaphid_build_cont(out[packets], cid, seq, msg + offset, n);
        packets++;
        offset += n;
        seq++;
        if (seq > 0x7f) {
            return 0;
        }
    }

    return packets;
}
