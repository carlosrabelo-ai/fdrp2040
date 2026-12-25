# 003 — CTAPHID transport

- Status: `specified`
- Depends on: `001`, `002`

## Goal

A flashed `fdrp2040` device completes `CTAPHID_INIT` and multi-frame `CTAPHID_PING` when exercised by `demos/ctaphid_ping.sh` (or an equivalent raw CTAPHID client), proving HID framing, channel allocation, and keep-alive arming without requiring CTAP2 GetInfo.

## Invariants

From [000-constitution.md](000-constitution.md):

- HID reports are exactly 64 bytes; INIT packet payload capacity is 57 bytes; CONT packet payload capacity is 59 bytes; maximum reassembled message is 1200 bytes.
- Channel table has exactly 8 slots (`CTAPHID_MAX_CHANNELS = 8`) with least-recently-used recycling; broadcast CID `0xFFFFFFFF` is never allocated.
- Commands: `PING 0x01`, `MSG 0x03`, `INIT 0x06`, `WINK 0x08`, `CBOR 0x10`, `CANCEL 0x11`, `KEEPALIVE 0x3B`, `ERROR 0x3F`.
- Keep-alive interval is 100 ms while armed; status payload is `0x01` processing or `0x02` user presence needed.
- USB → CTAPHID layering only; static buffers only; `maxMsgSize = 1200`.
- Prototype hardware checkpoint for Milestone 1 must not depend on `authenticatorGetInfo` (owned by `005`).

## Behavior

### Constants and public header (`fdrp2040/src/ctaphid/ctaphid.h`)

```c
#define CTAPHID_PACKET_SIZE   64
#define CTAPHID_INIT_PAYLOAD  57
#define CTAPHID_CONT_PAYLOAD  59
#define CTAPHID_MAX_MESSAGE   1200
#define CTAPHID_BROADCAST_CID 0xFFFFFFFFu
#define CTAPHID_KEEPALIVE_MS  100
#define CTAPHID_MAX_CHANNELS  8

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
#define CTAPHID_ERR_INVALID_LEN     0x03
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

#define CTAPHID_KEEPALIVE_STATUS_PROCESSING 0x01
#define CTAPHID_KEEPALIVE_STATUS_UPNEEDED   0x02
```

```c
typedef struct {
    uint32_t cid;
    int is_init;
    uint8_t cmd;       /* command (INIT) or sequence number (CONT) */
    uint16_t bcnt;
    const uint8_t *payload;
    size_t payload_len;
} ctaphid_packet_view_t;

int ctaphid_parse_packet(const uint8_t pkt[CTAPHID_PACKET_SIZE], ctaphid_packet_view_t *out);
void ctaphid_build_init(uint8_t pkt[CTAPHID_PACKET_SIZE], uint32_t cid, uint8_t cmd,
                        uint16_t bcnt, const uint8_t *payload, size_t payload_len);
void ctaphid_build_cont(uint8_t pkt[CTAPHID_PACKET_SIZE], uint32_t cid, uint8_t seq,
                        const uint8_t *payload, size_t payload_len);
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
```

### Packet layouts and frame helpers (`ctaphid_frame.c`)

Each HID report is 64 bytes:

**INIT packet**:

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 4 | `CID` big-endian |
| 4 | 1 | `0x80 \| (cmd & 0x7F)` |
| 5 | 2 | `bcnt` big-endian |
| 7 | 57 | First payload chunk |

**CONT packet**:

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 4 | `CID` big-endian |
| 4 | 1 | Sequence `seq` in `0x00..0x7F` (high bit clear) |
| 5 | 59 | Payload continuation |

- `ctaphid_parse_packet` returns `-1` for NULL pointers; zeroes `*out`; parses big-endian CID; if bit 7 of byte 4 is set, sets `is_init=1`, `cmd=pkt[4]&0x7f`, `bcnt=BE16(pkt+5)`, `payload=pkt+7`, `payload_len=57`; otherwise returns `-1` if `pkt[4] > 0x7f`, else sets `is_init=0`, `cmd=pkt[4]` (sequence), `bcnt=0`, `payload=pkt+5`, `payload_len=59`; returns 0.
- `ctaphid_build_init` zeroes the 64-byte packet, writes CID, `0x80 | (cmd & 0x7f)`, BE16 `bcnt`, and copies at most 57 payload bytes; `ctaphid_build_cont` zeroes the packet, writes CID, `seq & 0x7f`, and copies at most 59 payload bytes.
- `ctaphid_fragment` returns 0 when `out==NULL`, `out_cap==0`, `msg_len>1200`, or `msg_len>0 && msg==NULL`; emits one INIT frame (`bcnt=msg_len`, up to 57 bytes) followed by CONT frames (up to 59 bytes, sequence starting at 0); returns 0 if `out_cap` is exceeded or sequence would exceed `0x7f`; returns the packet count. A zero-length message yields one zero-length INIT packet.

### Channel table, CIDs, reassembly, and keep-alive (`ctaphid.c`)

- Runtime state: 8 channels; each stores `cid`, `last_activity` (monotonic activity sequence), `in_use`, `assembling`, `cmd`, `bcnt`, `got`, `expect_seq`; shared RX buffer `s_rx_buf[1200]` with single owner `s_rx_owner`; shared CBOR response buffer `s_cbor_resp[1200]`; `s_next_cid` starts at 1; send/millis/wink callbacks default NULL; keep-alive state `s_ka_armed`, `s_ka_status`, `s_ka_cid` (default broadcast), `s_ka_last_ms`.
- CID allocation tries up to 256 candidates from `s_next_cid++`, wrapping to 1 when 0 or broadcast; skips 0, broadcast, and CIDs already in use; prefers a free slot; when full, recycles the least-recently-used in-use idle channel, excluding any channel still assembling, the shared RX owner slot, and the channel matching `s_ka_cid` while keep-alive is armed. If no slot is reclaimable, INIT responds with `CTAPHID_ERR_CHANNEL_BUSY` (`0x06`). Allocation clears channel assembly state, assigns CID, marks in-use, and records a fresh `last_activity`.
- Incoming packet dispatch ignores NULL/unparseable reports; INIT-type packets go through first-packet handling and CONTINUE packets through continuation handling.
  - On broadcast CID (`0xFFFFFFFF`), only `CTAPHID_INIT` is accepted; other commands answer `CTAPHID_ERR_INVALID_CHANNEL` (`0x0B`).
  - On an allocated CID, unknown CID answers `INVALID_CHANNEL`; INIT command on a non-broadcast CID also answers `INVALID_CHANNEL`.
  - First packet `bcnt > 1200` answers `CTAPHID_ERR_INVALID_LEN` (`0x03`). If the channel already assembles or another channel owns the shared RX buffer, answer `CHANNEL_BUSY` (`0x06`).
  - First packet starts assembly in `s_rx_buf`, copies up to 57 bytes, sets `expect_seq=0`; if `bcnt <= 57` (including 0), dispatch completes immediately.
  - CONTINUE packets for unknown CID answer `INVALID_CHANNEL`; if the channel is not assembling/not RX owner, or sequence mismatches `expect_seq`, clear assembly and answer `CTAPHID_ERR_INVALID_SEQ` (`0x04`); otherwise append up to 59 bytes and complete when `got >= bcnt`.
- Error responses are INIT packets with `CTAPHID_ERROR` (`0x3F`) command and a 1-byte error payload. Normal responses are fragmented on the same CID with INIT then CONT frames; helper send path transmits whole frames.
- Keep-alive: `ctaphid_keepalive_arm(status_byte)` arms periodic sends, stores status, adopts a channel CID after INIT or explicit channel activity, and resets the 100 ms timer baseline; `ctaphid_keepalive_disarm` clears the armed flag. `ctaphid_task` is a no-op when disarmed or when fewer than 100 ms elapsed since the last send; when due, it sends an INIT packet with command `KEEPALIVE` (`0x3B`), `bcnt=1`, and the 1-byte status payload on the keep-alive CID, then updates the timestamp.

### Command handling

| Command | Behavior |
| --- | --- |
| `CTAPHID_INIT` (`0x06`) | Requires broadcast CID and `bcnt == 8` (else `INVALID_CHANNEL` or `INVALID_LEN`). Allocates CID; responds with `bcnt=17` INIT packet on broadcast CID: 8-byte nonce echo, new CID big-endian, protocol version 2, device 1.0.0, capabilities `0x05` (`WINK \| CBOR`). Sets keep-alive CID to new CID. |
| `CTAPHID_PING` (`0x01`) | Reassembles request and echoes the full payload unchanged across INIT/CONT frames on the request CID. |
| `CTAPHID_WINK` (`0x08`) | Calls registered wink callback if present, then sends an empty WINK success response. |
| `CTAPHID_CANCEL` (`0x11`) | Responds with an empty CANCEL success INIT packet; idle cancellation is not an error. |
| `CTAPHID_MSG` (`0x03`) | U2F/CTAP1 is not implemented; responds with payload `0x6D 0x00` (ISO7816 INS not supported). |
| `CTAPHID_CBOR` (`0x10`) | Calls `ctap2_handle_cbor(rx, bcnt, resp, &resp_len)` with 1200-byte capacity; on API failure sends status-only byte `CTAP1_ERR_INVALID_COMMAND` (`0x01`). Foundation stage for this spec supplies a minimal dispatch stub returning status-only `0x01`; details are implemented in `005`–`007`. |
| Any other command | Sends `CTAPHID_ERROR` with `CTAPHID_ERR_INVALID_CMD` (`0x01`). |
| `CTAPHID_KEEPALIVE` (`0x3B`) | Device-sent only; received requests fall through to invalid command. |

### USB wiring (`src/main.c`, `src/usb/usb_descriptors.c`)

- `tud_hid_set_report_cb` accepts only `HID_REPORT_TYPE_OUTPUT` buffers of at least 64 bytes and forwards `buffer` to `ctaphid_on_hid_report_out`.
- `main.c` maintains a static 24 × 64-byte TX ring queue; `ctaphid_usb_send` drops when full, otherwise enqueues and flushes when `tud_hid_ready()` by calling `tud_hid_report(0, report, 64)`; `tud_hid_report_complete_cb` triggers another flush.
- `main.c` bridges millis to `up_millis_since_boot` and wink to `up_wink(250)` (user-presence implementation in `004`), registers send/millis/wink callbacks, and calls `ctaphid_init`, `ctaphid_usb_flush`, and `ctaphid_task` in its service loop.
- CMake firmware target includes `ctaphid_frame.c` and `ctaphid.c`.

### Host tests and hardware demo

- Catch2 cases: `ctaphid header constants` (`test_ctaphid_header.cpp`); `test_ctaphid_init_packet_layout` and `test_ctaphid_cont_seq` (`test_ctaphid_frame.cpp`); `test_ctaphid_init_allocates_cid` and `test_ctaphid_init_recycles_idle_cid` (`test_ctaphid_init.cpp`); `test_ctaphid_ping_reassembly` (`test_ctaphid_ping.cpp`); `test_ctaphid_cancel_idle_ok` (`test_ctaphid_cancel.cpp`); `test_ctaphid_keepalive_interval` (`test_ctaphid_keepalive.cpp`).
- `demos/ctaphid_ping.sh` discovers a FIDO hidraw device by env `FDRP2040_HID` or the sysfs report descriptor containing Usage Page `0xF1D0` bytes `06 D0 F1`, writes 65 bytes (`0x00` report ID + 64-byte CTAPHID frame), sends broadcast INIT with random nonce, validates nonce echo/CID/version/capabilities, sends a 77-byte multi-frame PING (57 + 20 bytes), verifies fragmentation reassembly and echo, and prints success; any failure prints `error: ...` and exits 1.

## Acceptance

- Host: `make test` passes the eight cases above; `make quality` stays green; firmware `make build` succeeds.
- Human checkpoint (hardware, Milestone 1): flash `fdrp2040.uf2`, confirm `lsusb -d 1209:0001`/`fido2-token -L`, and run `demos/ctaphid_ping.sh` to see INIT allocate a CID and 77-byte PING echo without invoking `fido2-token -I`.
- WINK: invoking `CTAPHID_WINK` triggers the registered LED callback (refined to `up_wink` in `004`), and CANCEL with no operation returns an empty success response.
- Explicit non-goal: `fido2-token -I` is not required for Milestone 1; GetInfo is implemented in `005`.

## Out of scope

- Flash KV, user-presence implementation, boot self-test, and crypto HAL (`004`).
- Full QCBOR-backed CTAP2 dispatch, provisioning, GetInfo, MakeCredential, GetAssertion (`005`).
- ClientPIN and `pinUvAuthParam` (`006`).
- Resident keys, GetNextAssertion, and Reset (`007`).
- Full public documentation (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 003.1 CTAPHID header and constants — add `fdrp2040/src/ctaphid/ctaphid.h` with packet sizes, command/error/capability/version constants, packet view type, and callback API; locked by `ctaphid header constants` in `fdrp2040/tests/test_ctaphid_header.cpp`.
- [ ] 003.2 Packet parse/build helpers — implement `fdrp2040/src/ctaphid/ctaphid_frame.c` INIT/CONT parse/build/fragment functions and add `test_ctaphid_init_packet_layout` / `test_ctaphid_cont_seq`; locked by those cases.
- [ ] 003.3 Channel table and INIT — implement 8-slot channel allocation, broadcast INIT response, and idle LRU recycling in `fdrp2040/src/ctaphid/ctaphid.c`; locked by `test_ctaphid_init_allocates_cid` and `test_ctaphid_init_recycles_idle_cid`.
- [ ] 003.4 PING reassembly — implement multi-frame receive assembly and response fragmentation for `CTAPHID_PING`; locked by `test_ctaphid_ping_reassembly`.
- [ ] 003.5 USB wiring and TX queue — forward HID OUT reports from `usb_descriptors.c` and add the 24-frame TX ring queue/callbacks in `src/main.c`; locked by `make build` and hardware INIT/PING.
- [ ] 003.6 Keep-alive timer — implement `ctaphid_keepalive_arm`/`disarm` and 100 ms `ctaphid_task` sends with injectable millis callback; locked by `test_ctaphid_keepalive_interval`.
- [ ] 003.7 WINK command — implement `CTAPHID_WINK` callback invocation and empty success response; locked by `make build` and hardware LED wink check.
- [ ] 003.8 CANCEL command — implement idle `CTAPHID_CANCEL` empty success response; locked by `test_ctaphid_cancel_idle_ok`.
- [ ] 003.9 CTAPHID_MSG response — implement U2F/CTAP1 absence response payload `0x6D 0x00` for `CTAPHID_MSG` and compile ctaphid sources into the firmware target; locked by `make build`.
- [ ] 003.10 CTAPHID_CBOR dispatch stub — route `CTAPHID_CBOR` to `ctap2_handle_cbor` with a minimal status-only `0x01` dispatch stub and compile the stub into the firmware target; locked by `make build` and `make test`.
- [ ] 003.11 Milestone 1 demo script — add `demos/ctaphid_ping.sh` with FIDO Usage Page discovery, report-ID-prefixed hidraw writes, INIT validation, multi-frame PING echo, and help output; locked by script run on hardware per Acceptance.
