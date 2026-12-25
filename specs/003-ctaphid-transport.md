# 003 — CTAPHID transport

- Status: `done`
- Depends on: `001`, `002`

## Goal

A flashed `fdrp2040` device completes `CTAPHID_INIT` and `CTAPHID_PING` when exercised by `demos/ctaphid_ping.sh` (or an equivalent raw CTAPHID client), proving HID framing, channel allocation, and keep-alive arming without requiring CTAP2 GetInfo.

## Invariants

From [000-constitution.md](000-constitution.md):

- HID reports are exactly 64 bytes; INIT payload capacity 57 bytes; CONT payload capacity 59 bytes.
- Commands: `PING 0x01`, `MSG 0x03`, `INIT 0x06`, `WINK 0x08`, `CBOR 0x10`, `CANCEL 0x11`, `KEEPALIVE 0x3B`.
- Keep-alive interval is **100 ms** during long operations or user-presence waits.
- Static buffers only; max assembled message size 1200 bytes.
- Modules: `src/ctaphid/ctaphid.c`, `src/ctaphid/ctaphid.h`; USB callbacks in descriptors/main route OUT reports into CTAPHID.
- Layering: USB → CTAPHID → (later) CTAP2.
- Early verification: Milestone 1 must not depend on `authenticatorGetInfo` (`005`).

## Behavior

### Packet layout

Each HID report is 64 bytes:

**INIT packet** (first packet of a transaction):

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 4 | `CID` (big-endian channel id) |
| 4 | 1 | Command byte with bit 7 set (`cmd \| 0x80`) |
| 5 | 2 | Payload length `bcnt` (big-endian) |
| 7 | 57 | Payload bytes (first chunk) |

**CONT packet**:

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 4 | `CID` |
| 4 | 1 | Sequence number `seq` in `0x00..0x7F` (bit 7 clear) |
| 5 | 59 | Payload continuation |

Broadcast CID for allocation: `0xFFFFFFFF`.

### Channel state machine

- Maintain a fixed table of concurrent channels (minimum **4** channels; compile-time `CTAPHID_MAX_CHANNELS`, currently 8).
- When the channel table is full on a broadcast `CTAPHID_INIT`, recycle the least-recently-used channel that is not assembling and is not the active keep-alive channel; if none is reclaimable, return `CTAPHID_ERR_CHANNEL_BUSY` (`0x06`).
- On `CTAPHID_INIT` with broadcast CID and 8-byte nonce payload: allocate a free CID (non-zero, not `0xFFFFFFFF`), respond with nonce echo plus new CID and interface version fields per CTAPHID INIT response layout:
  - Echo 8-byte nonce
  - 4-byte allocated `CID`
  - `CTAPHID_PROTOCOL_VERSION` = `2`
  - `major`, `minor`, `build` device version bytes (project constants `1,0,0`)
  - `capabilities` bitfield: set `CAPABILITY_WINK` (`0x01`) and `CAPABILITY_CBOR` (`0x04`)
- Reject CONT packets for unknown CIDs with `CTAPHID_ERR_INVALID_CHANNEL`.
- Reassemble multi-frame messages into a static buffer of 1200 bytes; if `bcnt` > 1200, respond with CTAPHID error command `0xBF` and error byte `CTAPHID_ERR_INVALID_LEN` (`0x03`).
- On channel busy / invalid seq, send the corresponding CTAPHID error codes:
  - `CTAPHID_ERR_INVALID_CMD` `0x01`
  - `CTAPHID_ERR_INVALID_PAR` `0x02`
  - `CTAPHID_ERR_INVALID_LEN` `0x03`
  - `CTAPHID_ERR_INVALID_SEQ` `0x04`
  - `CTAPHID_ERR_MSG_TIMEOUT` `0x05`
  - `CTAPHID_ERR_CHANNEL_BUSY` `0x06`
  - `CTAPHID_ERR_LOCK_REQUIRED` `0x0A`
  - `CTAPHID_ERR_INVALID_CHANNEL` `0x0B`
  - `CTAPHID_ERR_OTHER` `0x7F`

Error response packet: INIT-style with command `0xBF` (`CTAPHID_ERROR` = `0x3F | 0x80`) and 1-byte error payload.

### Command handling (this spec)

| Command | Behavior |
| --- | --- |
| `CTAPHID_INIT` (`0x06`) | Allocate CID; respond as above |
| `CTAPHID_PING` (`0x01`) | Echo the full request payload unmodified across as many INIT/CONT response frames as needed |
| `CTAPHID_WINK` (`0x08`) | Trigger LED wink (stub toggle allowed until `004` refines `up_wink`); respond with empty success payload |
| `CTAPHID_CANCEL` (`0x11`) | Cancel any in-progress CBOR/MSG operation on that CID. If nothing is in progress, respond with an empty success INIT packet for `CANCEL` (no error). |
| `CTAPHID_CBOR` (`0x10`) | Until `005` implements dispatch, respond with a CTAP2 status-only payload whose single byte is `CTAP1_ERR_INVALID_COMMAND` (`0x01`) (no CBOR map). Must not hang or leave the channel busy. |
| `CTAPHID_MSG` (`0x03`) | U2F/CTAP1 is not implemented; respond with ISO7816 status bytes `0x6D00` (INS not supported) as the MSG response payload. Must not hang. |
| `CTAPHID_KEEPALIVE` (`0x3B`) | Device **sends** keep-alive INIT packets every 100 ms while keep-alive is armed; payload status byte `0x01` (processing) or `0x02` (user presence needed). Arm/disarm API is part of this spec so `004`/`005` can use it. |

### Public API (`ctaphid.h`)

```c
#define CTAPHID_PACKET_SIZE      64
#define CTAPHID_INIT_PAYLOAD     57
#define CTAPHID_CONT_PAYLOAD     59
#define CTAPHID_MAX_MESSAGE      1200
#define CTAPHID_BROADCAST_CID    0xFFFFFFFFu
#define CTAPHID_KEEPALIVE_MS     100

void ctaphid_init(void);
void ctaphid_task(void); /* call from main loop; send keep-alives when armed */
void ctaphid_on_hid_report_out(const uint8_t report[CTAPHID_PACKET_SIZE]);
typedef void (*ctaphid_send_fn)(const uint8_t report[CTAPHID_PACKET_SIZE]);
void ctaphid_set_send_function(ctaphid_send_fn fn);
void ctaphid_keepalive_arm(uint8_t status_byte); /* 0x01 or 0x02 */
void ctaphid_keepalive_disarm(void);
```

- `main.c` registers the send function that calls `tud_hid_report` (or equivalent) and forwards OUT reports to `ctaphid_on_hid_report_out`.
- Fragmentation of responses uses INIT then CONT with incrementing `seq` starting at 0.

### Host unit tests

- `test_ctaphid_init_packet_layout`
- `test_ctaphid_cont_seq`
- `test_ctaphid_ping_reassembly` (simulate multi-frame PING)
- `test_ctaphid_init_allocates_cid` (nonce echo + non-broadcast CID)
- `test_ctaphid_init_recycles_idle_cid` (full table recycles the least-recently-used idle CID)
- `test_ctaphid_keepalive_interval` (arming schedules sends every 100 ms in a simulated clock)
- `test_ctaphid_cancel_idle_ok` (CANCEL with no work returns empty success)

### Hardware demo (`demos/ctaphid_ping.sh`)

- Opens the HID device (path from env or first FIDO Usage Page device).
- Sends `CTAPHID_INIT`, checks nonce echo and allocated CID.
- Sends `CTAPHID_PING` with a known payload (including a multi-frame payload > 57 bytes) and checks echo.
- Must **not** call `authenticatorGetInfo` / must **not** require `fido2-token -I` to pass.
- Optionally documents `fido2-token -L` as a pre-check that the device is listed.

## Acceptance

- Host: `make test` includes the CTAPHID tests named above and passes under `make quality`.
- Human checkpoint (hardware, Milestone 1): flash `fdrp2040.uf2`, confirm `fido2-token -L` still lists the device, then run `demos/ctaphid_ping.sh` successfully for INIT and PING.
- WINK: invoking `CTAPHID_WINK` (via the demo script or a one-shot tool) produces visible LED activity.
- Explicit non-goal: `fido2-token -I` is expected to fail or report incomplete info until GetInfo in `005`; that failure must not block Milestone 1.

## Out of scope

- Flash KV, BOOTSEL presence implementation details, crypto HAL (`004`).
- QCBOR and real `authenticatorGetInfo` / MakeCredential / GetAssertion (`005`).
- ClientPIN, resident keys, Reset (`006`).
- Full documentation (`007`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [x] 003.1 CTAPHID headers and constants — add `src/ctaphid/ctaphid.h` with packet sizes, command codes, error codes, and public API declarations; locked by host compile of a header-consuming stub in `fdrp2040/tests/`.
- [x] 003.2 Packet parse/build helpers — implement INIT/CONT parse and response fragmentation helpers with static buffers; locked by `test_ctaphid_init_packet_layout` and `test_ctaphid_cont_seq`.
- [x] 003.3 Channel table and INIT — implement CID allocation and `CTAPHID_INIT` response; locked by `test_ctaphid_init_allocates_cid`.
- [x] 003.4 PING path — implement `CTAPHID_PING` echo with multi-frame reassembly/fragmentation; locked by `test_ctaphid_ping_reassembly`.
- [x] 003.5 USB wiring — connect TinyUSB HID OUT/IN callbacks in `main.c` / USB layer to `ctaphid_*`; locked by `make build`.
- [x] 003.6 Keep-alive timer — implement `ctaphid_keepalive_arm`/`disarm` and 100 ms send in `ctaphid_task`; locked by `test_ctaphid_keepalive_interval`.
- [x] 003.7 WINK command — implement `CTAPHID_WINK` with LED stub toggle and empty success response; locked by `make build` and visual LED check.
- [x] 003.8 CANCEL command — implement `CTAPHID_CANCEL` idle-success behavior; locked by `test_ctaphid_cancel_idle_ok`.
- [x] 003.9 Milestone 1 demo — add `demos/ctaphid_ping.sh` that performs INIT+PING only; locked by script presence and successful hardware run per Acceptance.
