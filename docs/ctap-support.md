# CTAP support

The firmware implements FIDO2/CTAP2 (`FIDO_2_0`) over CTAPHID USB HID.
U2F/CTAP1 is not implemented. This page lists supported commands and limits;
the numbered specifications under `specs/` are normative.

## CTAPHID commands (`HID` 64-byte IN/OUT reports)

| Command | Code | Support | Notes |
| --- | --- | --- | --- |
| `CTAPHID_PING` | `0x01` | Supported | Echoes the full payload, fragmented across INIT/CONT |
| `CTAPHID_MSG` | `0x03` | Not implemented | Returns ISO7816 `0x6D00` (INS not supported) |
| `CTAPHID_INIT` | `0x06` | Supported | Allocates a CID and returns protocol/version/capabilities |
| `CTAPHID_WINK` | `0x08` | Supported | LED wink (250 ms), empty success response |
| `CTAPHID_CBOR` | `0x10` | Supported | Reassembles and dispatches CTAP2 CBOR messages |
| `CTAPHID_CANCEL` | `0x11` | Supported | Empty success response when idle |
| `CTAPHID_KEEPALIVE` | `0x3B` | Device-sent | Every 100 ms while armed: `0x01` processing, `0x02` UP needed |

- INIT payload capacity: 57 bytes; CONT payload capacity: 59 bytes.
- Maximum reassembled message size: `maxMsgSize = 1200` bytes.
- Channel table: 8 channels; a full table recycles the least-recently-used idle
  channel (keeping any channel mid-assembly or holding an armed keep-alive),
  otherwise returns `CTAPHID_ERR_CHANNEL_BUSY` (`0x06`).
- INIT response capabilities advertise WINK (`0x01`) and CBOR (`0x04`), i.e.
  `0x05`.

## CTAP2 commands

| Command | Code | Support | Notes |
| --- | --- | --- | --- |
| `authenticatorMakeCredential` | `0x01` | Supported | ES256 (`-7`), packed self-attestation, non-resident and `rk=true` |
| `authenticatorGetAssertion` | `0x02` | Supported | `allowList` (resident or non-resident) or resident lookup by `rpId` |
| `authenticatorGetInfo` | `0x04` | Supported | See options below |
| `authenticatorClientPIN` | `0x06` | Supported | Protocol 1 only; see subcommands below |
| `authenticatorReset` | `0x07` | Supported | Requires boot ≤ 10 s and user presence |
| `authenticatorGetNextAssertion` | `0x08` | Supported | Continues enumeration after `numberOfCredentials > 1` |

### `authenticatorGetInfo` response

| Field | Value |
| --- | --- |
| `versions` (`0x01`) | `FIDO_2_0` (U2F is not advertised) |
| `aaguid` (`0x03`) | 16 bytes from flash |
| `options` (`0x04`) | `rk: true`, `up: true`, `clientPin: <state>` |
| `maxMsgSize` (`0x05`) | `1200` |
| `pinUvAuthProtocols` (`0x06`) | `[1]` |

### ClientPIN subcommands (protocol 1)

| Subcommand | Code | Behavior |
| --- | --- | --- |
| `getRetries` | `0x01` | `{0x03: pinRetries}` (reports 8 when no PIN is set) |
| `getKeyAgreement` | `0x02` | COSE_Key for the ephemeral P-256 key-agreement public key |
| `setPIN` | `0x03` | Stores `LEFT(SHA-256(PIN), 16)`, sets retries to 8 |
| `changePIN` | `0x04` | Verifies encrypted old PIN hash and updates the PIN |
| `getPINToken` | `0x05` | Returns `{0x02: encrypted 32-byte pinUvAuthToken}` |

Limits and rules:

- Key agreement: ECDH P-256; shared secret `SHA-256(Z)` (protocol 1 KDF);
  AES-256-CBC with zero IV; HMAC-SHA-256 truncated to 16 bytes.
- PIN length: 4..63 bytes; `pinRetries` starts at 8 after setPIN/changePIN.
- Wrong PIN decrements `pinRetries`; at 0 further PIN operations return
  `CTAP2_ERR_PIN_BLOCKED` (`0x32`) until reset. Successful changePIN restores 8.
- `getPINToken` succeeds with a fresh token and invalidates any previous one;
  setPIN/changePIN also invalidate the retained token.
- When `clientPin` is true, MakeCredential and GetAssertion require
  `pinUvAuthProtocol = 1` and `pinUvAuthParam =
  LEFT(HMAC-SHA-256(pinUvAuthToken, clientDataHash), 16)`. Missing fields return
  `CTAP2_ERR_PIN_REQUIRED` (`0x36`); bad protocol/token/HMAC returns
  `CTAP2_ERR_PIN_AUTH_INVALID` (`0x33`); blocked retries return
  `CTAP2_ERR_PIN_BLOCKED` (`0x32`).

## Credential limits

- Non-resident credential ID: 97 bytes (version, `rpIdHash`, nonce, HMAC tag).
- Resident credential ID: 32 bytes.
- Resident slots: 8 (`rk_0`..`rk_7`); full store returns
  `CTAP2_ERR_KEY_STORE_FULL` (`0x28`).
- Resident user metadata caps: user id 32 bytes, user name 16 bytes, display
  name 16 bytes (truncated at registration).
- Signature counters are uint32; overflow/underflow guards reject further
  increments.

## `authenticatorReset`

- Allowed only when `up_millis_since_boot() <= 10000` (10-second window).
- Requires user presence (BOOTSEL) while keep-alive status `0x02` is armed.
  Missing presence or an expired window returns `CTAP2_ERR_NOT_ALLOWED`
  (`0x30`).
- Wipes the managed 64 KiB flash KV region, generates a new master key and
  AAGUID, clears PIN state and all `rk_*` slots, and resets `sign_count` to 0.

## Error statuses used

| Status | Code | Meaning |
| --- | --- | --- |
| `CTAP2_OK` | `0x00` | Success |
| `CTAP1_ERR_INVALID_COMMAND` | `0x01` | Unknown/unsupported command or internal failure |
| `CTAP2_ERR_INVALID_CBOR` | `0x12` | Malformed CBOR |
| `CTAP2_ERR_MISSING_PARAMETER` | `0x14` | Required field missing/invalid |
| `CTAP2_ERR_UNSUPPORTED_ALGORITHM` | `0x26` | ES256 not offered |
| `CTAP2_ERR_KEY_STORE_FULL` | `0x28` | No free resident slot |
| `CTAP2_ERR_NO_CREDENTIALS` | `0x2E` | No matching credential |
| `CTAP2_ERR_USER_ACTION_TIMEOUT` | `0x2F` | User presence timed out |
| `CTAP2_ERR_NOT_ALLOWED` | `0x30` | Operation not allowed (e.g. reset window) |
| `CTAP2_ERR_PIN_INVALID` | `0x31` | Wrong PIN |
| `CTAP2_ERR_PIN_BLOCKED` | `0x32` | PIN retries exhausted |
| `CTAP2_ERR_PIN_AUTH_INVALID` | `0x33` | Invalid PIN auth/token |
| `CTAP2_ERR_PIN_REQUIRED` | `0x36` | PIN auth required |

## Out of scope

CTAP 2.1 credential management, large blobs, biometrics, configuration
commands, PIN protocol 2, `hmac-secret`/extensions, and U2F/CTAP1 are not
implemented. `fido2-token -L -r`, `-I -c`, and `-D` require credential
management and are expected to fail; use assertions to exercise resident
credentials (see `demos/conformance.md`).
