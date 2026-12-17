#include "ctaphid/ctaphid.h"

#include <string.h>

typedef struct {
    uint32_t cid;
    int in_use;
} ctaphid_channel_t;

static ctaphid_channel_t s_channels[CTAPHID_MAX_CHANNELS];
static ctaphid_send_fn s_send;
static uint32_t s_next_cid = 1u;

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

static void send_packet(const uint8_t pkt[CTAPHID_PACKET_SIZE])
{
    if (s_send != NULL) {
        s_send(pkt);
    }
}

static void send_error(uint32_t cid, uint8_t err)
{
    uint8_t pkt[CTAPHID_PACKET_SIZE];
    ctaphid_build_init(pkt, cid, CTAPHID_ERROR, 1, &err, 1);
    send_packet(pkt);
}

static int channel_index(uint32_t cid)
{
    for (int i = 0; i < CTAPHID_MAX_CHANNELS; i++) {
        if (s_channels[i].in_use && s_channels[i].cid == cid) {
            return i;
        }
    }
    return -1;
}

static uint32_t allocate_cid(void)
{
    for (int attempt = 0; attempt < 256; attempt++) {
        uint32_t cid = s_next_cid++;
        if (s_next_cid == 0u || s_next_cid == CTAPHID_BROADCAST_CID) {
            s_next_cid = 1u;
        }
        if (cid == 0u || cid == CTAPHID_BROADCAST_CID) {
            continue;
        }
        if (channel_index(cid) >= 0) {
            continue;
        }

        for (int i = 0; i < CTAPHID_MAX_CHANNELS; i++) {
            if (!s_channels[i].in_use) {
                s_channels[i].cid = cid;
                s_channels[i].in_use = 1;
                return cid;
            }
        }
        return 0; /* table full */
    }
    return 0;
}

static void handle_init(uint32_t req_cid, const uint8_t *payload, uint16_t bcnt)
{
    if (bcnt != 8) {
        send_error(req_cid, CTAPHID_ERR_INVALID_LEN);
        return;
    }

    /* INIT for channel allocation uses the broadcast CID. */
    if (req_cid != CTAPHID_BROADCAST_CID) {
        send_error(req_cid, CTAPHID_ERR_INVALID_CHANNEL);
        return;
    }

    uint32_t new_cid = allocate_cid();
    if (new_cid == 0u) {
        send_error(req_cid, CTAPHID_ERR_CHANNEL_BUSY);
        return;
    }

    uint8_t resp[17];
    memcpy(resp, payload, 8);
    write_be32(&resp[8], new_cid);
    resp[12] = CTAPHID_PROTOCOL_VERSION;
    resp[13] = CTAPHID_DEVICE_VERSION_MAJOR;
    resp[14] = CTAPHID_DEVICE_VERSION_MINOR;
    resp[15] = CTAPHID_DEVICE_VERSION_BUILD;
    resp[16] = (uint8_t)(CTAPHID_CAPABILITY_WINK | CTAPHID_CAPABILITY_CBOR);

    uint8_t pkt[CTAPHID_PACKET_SIZE];
    ctaphid_build_init(pkt, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 17, resp, sizeof(resp));
    send_packet(pkt);
}

void ctaphid_init(void)
{
    memset(s_channels, 0, sizeof(s_channels));
    s_send = NULL;
    s_next_cid = 1u;
}

void ctaphid_set_send_function(ctaphid_send_fn fn)
{
    s_send = fn;
}

void ctaphid_task(void)
{
    /* Keep-alive scheduling lands in a later task. */
}

void ctaphid_keepalive_arm(uint8_t status_byte)
{
    (void)status_byte;
}

void ctaphid_keepalive_disarm(void)
{
}

void ctaphid_on_hid_report_out(const uint8_t report[CTAPHID_PACKET_SIZE])
{
    ctaphid_packet_view_t view;

    if (report == NULL) {
        return;
    }
    if (ctaphid_parse_packet(report, &view) != 0) {
        return;
    }
    if (!view.is_init) {
        /* CONT handling lands with multi-frame reassembly. */
        return;
    }

    switch (view.cmd) {
    case CTAPHID_INIT:
        handle_init(view.cid, view.payload, view.bcnt);
        break;
    default:
        /* Other commands land in later tasks. */
        break;
    }
}
