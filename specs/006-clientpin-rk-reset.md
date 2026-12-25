# 006 — ClientPIN, resident keys, and Reset

- Status: `implementing`
- Depends on: `001`, `002`, `003`, `004`, `005`

## Goal

A host can set and use ClientPIN protocol 1, create resident Passkeys (`rk: true`), reset the authenticator within the post-boot presence window, and validate those flows with `fido2-token`, `fido2-cred`, and `fido2-assert`.

## Invariants

From [000-constitution.md](000-constitution.md):

- ClientPIN protocol 1: ECDH P-256 + `SHA-256(Z)` + AES-256-CBC.
- Subcommands: `getRetries`, `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken`.
- `pinRetries` persisted; lock after **8** consecutive failures.
- `authenticatorReset` requires physical presence within **10 seconds** after boot; regenerates master key and AAGUID; securely erases the flash KV region.
- Resident credentials stored in flash slots (`rk_N`).
- Keep-alives every 100 ms during PIN entry waits and crypto.
- GetInfo `options.clientPin` becomes true once a PIN is set; `options.rk` true when resident credentials are supported (this spec).

## Behavior

### ClientPIN (`authenticatorClientPIN` / `0x06`)

Protocol version: **1** only (`pinUvAuthProtocol` = 1).

#### Key agreement

- Device holds a P-256 key agreement keypair for PIN protocol (regenerated on boot is acceptable for protocol 1 `getKeyAgreement`).
- `getKeyAgreement` returns a COSE_Key for the authenticator public key.

#### Shared secret

1. ECDH with platform ephemeral public key → shared point.
2. `sharedSecret = SHA-256(Z)`, where `Z` is the ECDH shared point x-coordinate; use `sharedSecret` directly as the 32-byte AES-256-CBC key and HMAC-SHA-256 key per CTAP2 pinUvAuthProtocol 1.
3. AES-256-CBC with CTAP2 protocol 1 IV/padding rules for `pinAesKey` operations.

#### `setPIN`

- Fails if PIN already set with `CTAP2_ERR_NOT_ALLOWED` (`0x30`).
- New PIN length: 4..63 UTF-8 bytes.
- Store `pin_hash = LEFT(SHA-256(PIN), 16)` in flash and set `pin_retries` to 8; GetInfo `clientPin` option becomes true.

#### `getRetries`

- Returns `CTAP2_OK` with CBOR map `{0x03: pinRetries}`; when no PIN is set, reports **8**.

#### `changePIN`

- Requires valid PIN proof (`pinUvAuthParam` over `newPinEnc || pinHashEnc`) and matching encrypted old PIN hash; on old-PIN mismatch decrement `pinRetries` and include the remaining retries in `{0x03: pinRetries}`; at 0, refuse further PIN operations with `CTAP2_ERR_PIN_BLOCKED` (`0x32`) and retries `0`.
- On success, update the PIN hash and restore `pin_retries` to 8.

#### `getPINToken`

- Fails with `CTAP2_ERR_NOT_ALLOWED` when no PIN is set.
- Generates a fresh random 32-byte `pinUvAuthToken`, retains it in RAM for later `pinUvAuthParam` verification, and returns `CTAP2_OK` with CBOR map `{0x02: pinUvAuthToken}` encrypted with AES-256-CBC (`pinAesKey`, zero IV). A later `setPIN`/`changePIN` invalidates the retained token.
- On bad PIN: decrement retries; at 0 return `CTAP2_ERR_PIN_BLOCKED` (`0x32`) with retries `0`; otherwise respond `CTAP2_ERR_PIN_INVALID` (`0x31`) with retries remaining in `{0x03: pinRetries}`.

#### Retries

- Persisted key `pin_retries` (uint8). Initial value after `setPIN`: **8**.
- Hard block at 0 until `authenticatorReset`.

### Resident keys (Passkeys)

- When MakeCredential `options.rk` is true (and PIN requirements satisfied when `clientPin` is set / `pinUvAuthParam` present as required):
  - Allocate a free slot `rk_0` .. `rk_{N-1}` (N compile-time, minimum **8** slots).
  - Persist: `rpIdHash`, user id, user name/displayName (truncated to fixed caps), credential public key, credential id, per-credential `signCount` (uint32).
  - **Normative private-key storage:** 32-byte private seed encrypted with AES-256-CBC using key `HMAC-SHA256(master_key, "rk-wrap")[0..31]` and a per-slot IV stored alongside.
- GetAssertion without allowList enumerates resident credentials for `rpId`; when multiple credentials match, the response includes `numberOfCredentials` (`0x05`) and opens a short-lived enumeration cursor.
- `authenticatorGetNextAssertion` (`0x08`) returns the remaining resident assertions using the saved `rpIdHash`, `clientDataHash`, and UV/UP flags; it returns `CTAP2_ERR_NO_CREDENTIALS` (`0x2E`) once exhausted. Calling it with no active cursor returns `CTAP2_ERR_NOT_ALLOWED` (`0x30`). Any other CTAP2 command clears the cursor.
- GetInfo `options.rk` becomes true in this spec.

### `authenticatorReset` (`0x07`)

1. If `up_millis_since_boot() > 10000`, return `CTAP2_ERR_NOT_ALLOWED` (`0x30`).
2. Require user presence within the remaining window (keep-alive status `0x02`); absence returns `CTAP2_ERR_NOT_ALLOWED` (`0x30`).
3. `flash_kv_format()` erase of the managed 64 KiB region.
4. Generate new `master_key` and `aaguid`; clear PIN state and all `rk_*` slots; reset `sign_count`.
5. Respond success `0x00`.

### MakeCredential / GetAssertion updates

- When `clientPin` is true, require `pinUvAuthProtocol = 1` and `pinUvAuthParam = LEFT(HMAC-SHA-256(pinUvAuthToken, clientDataHash), 16)` on MakeCredential and GetAssertion. Missing fields return `CTAP2_ERR_PIN_REQUIRED` (`0x36`); an unsupported protocol, missing/expired token, or mismatched HMAC returns `CTAP2_ERR_PIN_AUTH_INVALID` (`0x33`); a blocked retry counter returns `CTAP2_ERR_PIN_BLOCKED` (`0x32`). Set the UV flag (`0x04`) in authenticator data when verified.
- Per-resident `signCount` increments on assertion for that slot.
- Non-resident path from `005` remains supported.

### Conformance demos

`demos/conformance.md` documents working libfido2 commands for PIN, resident credentials, assertion, and reset (exact flags for the reference libfido2 version).

## Acceptance

- Host tests:
  - `test_clientpin_retry_clamp`
  - `test_rk_slot_alloc`
  - `test_reset_window`
- **Mid-spec checkpoints:**
  - After setPIN: `fido2-token -I` shows `clientPin` true; bad PIN decrements retries.
  - After resident MakeCredential: resident credential appears in subsequent assertions for that rpId.
- **End human checkpoint (Milestone 4):**
  - Set PIN, make resident credential, assert with PIN as required
  - Reset within 10 s of power-up with button press wipes PIN and credentials; GetInfo shows new AAGUID
  - `demos/conformance.md` steps succeed on reference hardware
- `make quality` green.

## Out of scope

- Expanding bilingual README and `docs/` guides (`007`).
- FIDO Certification formal lab submission artifacts.
- Additional PIN protocols beyond protocol 1.
- CDC/MSC or non-HID transports.

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [x] 006.1 ClientPIN key agreement — implement `getKeyAgreement` and COSE_Key response; locked by host/firmware self-test of public key length/format.
- [x] 006.2 ClientPIN shared secret — implement ECDH + `SHA-256(Z)` protocol 1 key derivation; locked by host test of derived key lengths.
- [x] 006.3 setPIN — persist PIN hash (`LEFT(SHA-256(PIN), 16)`) and initialize retries to 8; locked by hardware set-PIN and GetInfo `clientPin` true.
- [x] 006.4 changePIN and retries — implement changePIN and `test_clientpin_retry_clamp` (block at 0); locked by that test and a bad-PIN hardware check.
- [x] 006.5 getPINToken — issue encrypted pinUvAuthToken; locked by hardware getPINToken success path.
- [x] 006.6 pinUvAuthParam enforcement — require/verify PIN token on MakeCredential/GetAssertion when PIN is set; locked by hardware gated make/assert.
- [x] 006.7 Resident key slots — flash-backed `rk_*` storage and MakeCredential `rk=true`; locked by `test_rk_slot_alloc` and `fido2-cred` resident registration.
- [x] 006.8 GetNextAssertion — implement `0x08` enumeration cursor for multiple resident matches; locked by a two-credential assertion scenario or documented single-match policy test when only one slot is filled.
- [x] 006.9 authenticatorReset — 10 s boot window, presence, format, regenerate secrets; locked by `test_reset_window` and hardware reset check.
- [ ] 006.10 Conformance demo — add `demos/conformance.md` listing Milestone 4 libfido2 commands; locked by file presence and successful dry-run notes in Acceptance.
