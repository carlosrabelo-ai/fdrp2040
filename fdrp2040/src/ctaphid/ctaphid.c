#include "ctaphid/ctaphid.h"

#include "ctap2/ctap2.h"

#include <string.h>

typedef struct {
    uint32_t cid;
    uint32_t last_activity;
    int in_use;
    int assembling;
    uint8_t cmd;
    uint16_t bcnt;
    uint16_t got;
    uint8_t expect_seq;
} ctaphid_channel_t;

static ctaphid_channel_t s_channels[CTAPHID_MAX_CHANNELS];
static ctaphid_send_fn s_send;
static ctaphid_millis_fn s_millis;
static ctaphid_wink_fn s_wink;
static uint32_t s_next_cid = 1u;
static uint32_t s_activity_seq;
static uint8_t s_rx_buf[CTAPHID_MAX_MESSAGE];
static uint8_t s_cbor_resp[CTAPHID_MAX_MESSAGE];
static int s_rx_owner = -1; /* channel index holding s_rx_buf, or -1 */

static int s_ka_armed;
static uint8_t s_ka_status;
static uint32_t s_ka_cid;
static uint32_t s_ka_last_ms;

static void write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

static uint32_t now_ms(void)
{
    if (s_millis != NULL) {
        return s_millis();
    }
    return 0;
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

static void send_message(uint32_t cid, uint8_t cmd, const uint8_t *msg, size_t msg_len)
{
    uint8_t pkt[CTAPHID_PACKET_SIZE];
    size_t offset = 0;
    size_t first = msg_len < CTAPHID_INIT_PAYLOAD ? msg_len : CTAPHID_INIT_PAYLOAD;

    ctaphid_build_init(pkt, cid, cmd, (uint16_t)msg_len, msg, first);
    send_packet(pkt);
    offset = first;

    uint8_t seq = 0;
    while (offset < msg_len) {
        size_t remain = msg_len - offset;
        size_t n = remain < CTAPHID_CONT_PAYLOAD ? remain : CTAPHID_CONT_PAYLOAD;
        ctaphid_build_cont(pkt, cid, seq, msg + offset, n);
        send_packet(pkt);
        offset += n;
        seq++;
    }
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

static void clear_assembly(int idx)
{
    if (idx < 0 || idx >= CTAPHID_MAX_CHANNELS) {
        return;
    }
    s_channels[idx].assembling = 0;
    s_channels[idx].cmd = 0;
    s_channels[idx].bcnt = 0;
    s_channels[idx].got = 0;
    s_channels[idx].expect_seq = 0;
    if (s_rx_owner == idx) {
        s_rx_owner = -1;
    }
}

static void touch_channel(int idx)
{
    if (idx < 0 || idx >= CTAPHID_MAX_CHANNELS) {
        return;
    }
    s_activity_seq++;
    s_channels[idx].last_activity = s_activity_seq;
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

        int slot = -1;
        for (int i = 0; i < CTAPHID_MAX_CHANNELS; i++) {
            if (!s_channels[i].in_use) {
                slot = i;
                break;
            }
        }

        if (slot < 0) {
            /* Recycle the least-recently-used idle channel when the table is full. */
            for (int i = 0; i < CTAPHID_MAX_CHANNELS; i++) {
                if (!s_channels[i].in_use || s_channels[i].assembling || s_rx_owner == i) {
                    continue;
                }
                if (s_ka_armed && s_channels[i].cid == s_ka_cid) {
                    continue;
                }
                if (slot < 0 || s_channels[i].last_activity < s_channels[slot].last_activity) {
                    slot = i;
                }
            }
        }

        if (slot < 0) {
            return 0;
        }

        clear_assembly(slot);
        s_channels[slot].cid = cid;
        s_channels[slot].in_use = 1;
        touch_channel(slot);
        return cid;
    }
    return 0;
}

static void handle_init_cmd(uint32_t req_cid, const uint8_t *payload, uint16_t bcnt)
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

    s_ka_cid = new_cid;

    uint8_t pkt[CTAPHID_PACKET_SIZE];
    ctaphid_build_init(pkt, CTAPHID_BROADCAST_CID, CTAPHID_INIT, 17, resp, sizeof(resp));
    send_packet(pkt);
}

static void handle_complete(int idx)
{
    ctaphid_channel_t *ch = &s_channels[idx];
    uint8_t cmd = ch->cmd;
    uint16_t bcnt = ch->bcnt;
    uint32_t cid = ch->cid;

    clear_assembly(idx);
    touch_channel(idx);

    if (cmd == CTAPHID_PING) {
        send_message(cid, CTAPHID_PING, s_rx_buf, bcnt);
        return;
    }

    if (cmd == CTAPHID_WINK) {
        if (s_wink != NULL) {
            s_wink();
        }
        send_message(cid, CTAPHID_WINK, NULL, 0);
        return;
    }

    if (cmd == CTAPHID_CANCEL) {
        /* Idle or cancel in-progress work: empty success INIT for CANCEL. */
        send_message(cid, CTAPHID_CANCEL, NULL, 0);
        return;
    }

    if (cmd == CTAPHID_CBOR) {
        size_t resp_len = sizeof(s_cbor_resp);
        if (ctap2_handle_cbor(s_rx_buf, bcnt, s_cbor_resp, &resp_len) != 0) {
            uint8_t err = CTAP1_ERR_INVALID_COMMAND;
            send_message(cid, CTAPHID_CBOR, &err, 1);
            return;
        }
        send_message(cid, CTAPHID_CBOR, s_cbor_resp, resp_len);
        return;
    }

    if (cmd == CTAPHID_MSG) {
        uint8_t sw[2] = {0x6d, 0x00};
        send_message(cid, CTAPHID_MSG, sw, sizeof(sw));
        return;
    }

    send_error(cid, CTAPHID_ERR_INVALID_CMD);
}

static void begin_or_continue_init(const ctaphid_packet_view_t *view)
{
    if (view->cid == CTAPHID_BROADCAST_CID) {
        if (view->cmd == CTAPHID_INIT) {
            handle_init_cmd(view->cid, view->payload, view->bcnt);
        } else {
            send_error(view->cid, CTAPHID_ERR_INVALID_CHANNEL);
        }
        return;
    }

    int idx = channel_index(view->cid);
    if (idx < 0) {
        send_error(view->cid, CTAPHID_ERR_INVALID_CHANNEL);
        return;
    }
    touch_channel(idx);

    if (view->cmd == CTAPHID_INIT) {
        handle_init_cmd(view->cid, view->payload, view->bcnt);
        return;
    }

    if (view->bcnt > CTAPHID_MAX_MESSAGE) {
        send_error(view->cid, CTAPHID_ERR_INVALID_LEN);
        return;
    }

    if (s_channels[idx].assembling || (s_rx_owner >= 0 && s_rx_owner != idx)) {
        send_error(view->cid, CTAPHID_ERR_CHANNEL_BUSY);
        return;
    }

    s_ka_cid = view->cid;

    size_t first = view->bcnt < CTAPHID_INIT_PAYLOAD ? view->bcnt : CTAPHID_INIT_PAYLOAD;
    memcpy(s_rx_buf, view->payload, first);
    s_rx_owner = idx;
    s_channels[idx].assembling = 1;
    s_channels[idx].cmd = view->cmd;
    s_channels[idx].bcnt = view->bcnt;
    s_channels[idx].got = (uint16_t)first;
    s_channels[idx].expect_seq = 0;

    if (s_channels[idx].got >= s_channels[idx].bcnt) {
        handle_complete(idx);
    }
}

static void handle_cont(const ctaphid_packet_view_t *view)
{
    int idx = channel_index(view->cid);
    if (idx < 0) {
        send_error(view->cid, CTAPHID_ERR_INVALID_CHANNEL);
        return;
    }
    touch_channel(idx);

    ctaphid_channel_t *ch = &s_channels[idx];
    if (!ch->assembling || s_rx_owner != idx) {
        send_error(view->cid, CTAPHID_ERR_INVALID_SEQ);
        return;
    }

    if (view->cmd != ch->expect_seq) {
        clear_assembly(idx);
        send_error(view->cid, CTAPHID_ERR_INVALID_SEQ);
        return;
    }

    size_t need = (size_t)(ch->bcnt - ch->got);
    size_t n = need < CTAPHID_CONT_PAYLOAD ? need : CTAPHID_CONT_PAYLOAD;
    memcpy(s_rx_buf + ch->got, view->payload, n);
    ch->got = (uint16_t)(ch->got + n);
    ch->expect_seq++;

    if (ch->got >= ch->bcnt) {
        handle_complete(idx);
    }
}

void ctaphid_init(void)
{
    memset(s_channels, 0, sizeof(s_channels));
    s_send = NULL;
    s_millis = NULL;
    s_wink = NULL;
    s_next_cid = 1u;
    s_activity_seq = 0;
    s_rx_owner = -1;
    memset(s_rx_buf, 0, sizeof(s_rx_buf));
    s_ka_armed = 0;
    s_ka_status = 0;
    s_ka_cid = CTAPHID_BROADCAST_CID;
    s_ka_last_ms = 0;
}

void ctaphid_set_send_function(ctaphid_send_fn fn)
{
    s_send = fn;
}

void ctaphid_set_millis_function(ctaphid_millis_fn fn)
{
    s_millis = fn;
}

void ctaphid_set_wink_function(ctaphid_wink_fn fn)
{
    s_wink = fn;
}

void ctaphid_task(void)
{
    if (!s_ka_armed) {
        return;
    }

    uint32_t now = now_ms();
    if ((uint32_t)(now - s_ka_last_ms) < CTAPHID_KEEPALIVE_MS) {
        return;
    }

    uint8_t pkt[CTAPHID_PACKET_SIZE];
    ctaphid_build_init(pkt, s_ka_cid, CTAPHID_KEEPALIVE, 1, &s_ka_status, 1);
    send_packet(pkt);
    s_ka_last_ms = now;
}

void ctaphid_keepalive_arm(uint8_t status_byte)
{
    s_ka_armed = 1;
    s_ka_status = status_byte;
    /* Next keep-alive is due after one full interval from arm time. */
    s_ka_last_ms = now_ms();
}

void ctaphid_keepalive_disarm(void)
{
    s_ka_armed = 0;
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

    if (view.is_init) {
        begin_or_continue_init(&view);
    } else {
        handle_cont(&view);
    }
}
