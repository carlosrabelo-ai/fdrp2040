# Architecture

`fdrp2040` is a single-application RP2040 firmware built on the Pico SDK. It
implements a FIDO2/CTAP2 authenticator over USB HID with no dynamic allocation
on firmware paths.

## Layers

```
USB HID (TinyUSB, 64-byte IN/OUT reports)
        │  CTAPHID framing / channels / keep-alive
        ▼
CTAPHID (fdrp2040/src/ctaphid)
        │  CTAPHID_CBOR reassembled messages
        ▼
CTAP2 (fdrp2040/src/ctap2)
        │  commands: MakeCredential, GetAssertion, GetInfo,
        │            ClientPIN, Reset, GetNextAssertion
        ▼
Credentials      Crypto HAL         Flash KV          Board
(cred/*)         (crypto_hal.*)     (flash_kv.*)       (user_presence.*)
        │              │                  │                   │
        └──── micro-ecc + MbedTLS ─────────┴──── flash region + BOOTSEL/LED
```

Protocol layers call downward only: USB → CTAPHID → CTAP2 → credential,
crypto, flash, and board helpers.

## USB and CTAPHID

- USB device descriptors: VID/PID default `0x1209`/`0x0001`, product string
  `fdrp2040 FIDO2 Key`, serial derived from `pico_get_unique_board_id_string`.
  The single interface is a FIDO HID interface (Usage Page `0xF1D0`, Usage
  `0x01`) with 64-byte interrupt IN and OUT reports. CDC and MSC are disabled.
- CTAPHID supports `INIT`, `PING`, `WINK`, `CANCEL`, `KEEPALIVE`, and `CBOR`.
  `CTAPHID_MSG` (U2F/CTAP1) is not implemented and returns ISO7816 `0x6D00`.
- Maximum reassembled CTAP message size is `maxMsgSize = 1200` bytes. INIT
  frames carry 57 payload bytes; CONT frames carry 59.
- The channel table holds 8 contexts. When full, a broadcast `CTAPHID_INIT`
  recycles the least-recently-used idle channel (not one currently assembling
  or holding an armed keep-alive); only if none can be recycled does it return
  `CTAPHID_ERR_CHANNEL_BUSY` (`0x06`).
- Keep-alives are sent every 100 ms while armed, with status `0x01`
  (processing) or `0x02` (user presence needed). The LED blinks while waiting
  for presence.

## CTAP2 commands

- `authenticatorMakeCredential` (`0x01`) creates non-resident credentials by
  default or resident credentials when `options.rk` is true, using packed
  self-attestation (`alg = -7`).
- `authenticatorGetAssertion` (`0x02`) resolves credentials through `allowList`
  (resident slot first, then non-resident verification) or, without an
  `allowList`, finds resident credentials for the `rpId`.
- `authenticatorGetInfo` (`0x04`) reports version `FIDO_2_0` (U2F is not
  advertised), AAGUID, options `rk`/`up`/`clientPin`, `maxMsgSize` 1200, and
  `pinUvAuthProtocols` `[1]`.
- `authenticatorClientPIN` (`0x06`) implements protocol 1 only:
  `getRetries`, `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken`.
  Shared secret is `SHA-256(Z)` where `Z` is the ECDH P-256 x-coordinate; the
  same 32 bytes are used as `pinAesKey` and `pinHmacKey`.
- `authenticatorReset` (`0x07`) is allowed only within 10 seconds of boot and
  requires user presence; it formats the flash KV region and regenerates
  master key/AAGUID.
- `authenticatorGetNextAssertion` (`0x08`) continues a resident-credential
  enumeration started by GetAssertion when `numberOfCredentials > 1`. The
  cursor is short-lived and is cleared by any other CTAP2 command.

When `clientPin` is set, MakeCredential and GetAssertion require
`pinUvAuthProtocol = 1` and `pinUvAuthParam = LEFT(HMAC-SHA-256(pinUvAuthToken,
clientDataHash), 16)`, and set the UV flag (`0x04`) in authenticator data.

## Credentials

### Non-resident

Credential ID layout (97 bytes):

```
version 0x01 | rpIdHash[32] | nonce[32] | HMAC-SHA256(master_key, version||rpIdHash||nonce)[32]
```

The P-256 private key is derived from
`HMAC-SHA256(master_key, "cred" || rpIdHash || nonce)` (with a uint32 LE
counter suffix if micro-ecc rejects the scalar). Registration does not write
flash.

### Resident (Passkeys)

Eight flash slots `rk_0`..`rk_7` each store a 247-byte record:

```
rpIdHash[32] | credId[32] | userIdLen(1)+userId[<=32] |
userNameLen(1)+userName[<=16] | displayNameLen(1)+displayName[<=16] |
publicKey[64] | encPrivSeed[32] | iv[16] | signCount(uint32 LE)
```

The 32-byte private seed is encrypted with AES-256-CBC using
`HMAC-SHA256(master_key, "rk-wrap")[0..31]` and a per-slot IV. Each resident
credential carries its own signature counter; non-resident assertions advance
the global `sign_count`.

## Memory and flash map

- **Zero heap**: all protocol buffers are static or stack arrays. Host tests
  may use libc; firmware `src/` does not call `malloc`/`free`/`new`/`delete`.
- **RAM**: TinyUSB HID buffers plus static CTAPHID RX/CBOR buffers
  (`2 × 1200` bytes), TX queue (`24 × 64` bytes), channel table, resident slot
  helpers, and PIN key-agreement/token state. Firmware stack is 2 KiB.
- **Flash persistence**: the last 64 KiB of SPI flash, starting at
  `PICO_FLASH_SIZE_BYTES - 0x10000` (for a 2 MiB Pico image this is
  `0x1F0000`):

```
base + 0x0000  superblock page (magic, version, generation, CRC32)
base + 0x0100  append-only log of CRC32-protected records
               (up to base + 0xFFFF, managed by flash_kv)
```

`flash_kv` writes full 256-byte pages, skips erased `0xff` padding between
pages, compacts when space runs out, and performs erase/program with interrupts
disabled in SRAM-resident code. Durable keys include `master_key`, `aaguid`,
`sign_count`, `pin_hash`, `pin_retries`, and `rk_N`.

## Out of scope

No Secure Element/OTP, no CDC/MSC transports, no U2F/CTAP1 command handling, and
no dynamic allocation or MbedTLS TLS/heap APIs.
