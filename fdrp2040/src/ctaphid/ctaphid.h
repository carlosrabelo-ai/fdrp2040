#ifndef FDRP2040_CTAPHID_H_
#define FDRP2040_CTAPHID_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CTAPHID_PACKET_SIZE   64
#define CTAPHID_INIT_PAYLOAD  57
#define CTAPHID_CONT_PAYLOAD  59
#define CTAPHID_MAX_MESSAGE   1200
#define CTAPHID_BROADCAST_CID 0xFFFFFFFFu
#define CTAPHID_KEEPALIVE_MS  100
#define CTAPHID_MAX_CHANNELS  4

#define CTAPHID_PING      0x01
#define CTAPHID_MSG       0x03
#define CTAPHID_INIT      0x06
#define CTAPHID_WINK      0x08
#define CTAPHID_CBOR      0x10
#define CTAPHID_CANCEL    0x11
#define CTAPHID_KEEPALIVE 0x3B
#define CTAPHID_ERROR     0x3F

#define CTAPHID_TYPE_INIT 0x80
#define CTAPHID_TYPE_CONT 0x00

#define CTAPHID_ERR_INVALID_CMD     0x01
#define CTAPHID_ERR_INVALID_PAR     0x02
#define CTAPHID_ERR_INVALID_LEN      0x03
#define CTAPHID_ERR_INVALID_SEQ     0x04
#define CTAPHID_ERR_MSG_TIMEOUT     0x05
#define CTAPHID_ERR_CHANNEL_BUSY    0x06
#define CTAPHID_ERR_LOCK_REQUIRED   0x0A
#define CTAPHID_ERR_INVALID_CHANNEL 0x0B
#define CTAPHID_ERR_OTHER           0x7F

#define CTAPHID_CAPABILITY_WINK 0x01
#define CTAPHID_CAPABILITY_CBOR 0x04

#define CTAPHID_PROTOCOL_VERSION 2
#define CTAPHID_DEVICE_VERSION_MAJOR 1
#define CTAPHID_DEVICE_VERSION_MINOR 0
#define CTAPHID_DEVICE_VERSION_BUILD 0

#define CTAPHID_KEEPALIVE_STATUS_PROCESSING    0x01
#define CTAPHID_KEEPALIVE_STATUS_UPNEEDED      0x02

typedef struct {
    uint32_t cid;
    int is_init;
    uint8_t cmd;  /* command without type bit (INIT) or seq (CONT) */
    uint16_t bcnt;
    const uint8_t *payload;
    size_t payload_len;
} ctaphid_packet_view_t;

/* Returns 0 on success, -1 if the packet type/layout is invalid. */
int ctaphid_parse_packet(const uint8_t pkt[CTAPHID_PACKET_SIZE], ctaphid_packet_view_t *out);

void ctaphid_build_init(uint8_t pkt[CTAPHID_PACKET_SIZE], uint32_t cid, uint8_t cmd,
                        uint16_t bcnt, const uint8_t *payload, size_t payload_len);

void ctaphid_build_cont(uint8_t pkt[CTAPHID_PACKET_SIZE], uint32_t cid, uint8_t seq,
                        const uint8_t *payload, size_t payload_len);

/* Write INIT+CONT frames for msg into out[]. Returns packet count, or 0 on error. */
size_t ctaphid_fragment(uint32_t cid, uint8_t cmd, const uint8_t *msg, size_t msg_len,
                        uint8_t out[][CTAPHID_PACKET_SIZE], size_t out_cap);

void ctaphid_init(void);
void ctaphid_task(void);
void ctaphid_on_hid_report_out(const uint8_t report[CTAPHID_PACKET_SIZE]);

typedef void (*ctaphid_send_fn)(const uint8_t report[CTAPHID_PACKET_SIZE]);
void ctaphid_set_send_function(ctaphid_send_fn fn);

typedef uint32_t (*ctaphid_millis_fn)(void);
void ctaphid_set_millis_function(ctaphid_millis_fn fn);

typedef void (*ctaphid_wink_fn)(void);
void ctaphid_set_wink_function(ctaphid_wink_fn fn);

void ctaphid_keepalive_arm(uint8_t status_byte);
void ctaphid_keepalive_disarm(void);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAPHID_H_ */
