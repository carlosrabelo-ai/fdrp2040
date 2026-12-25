# 006 — ClientPIN protocol 1

- Status: `specified`
- Depends on: `001`, `002`, `003`, `004`, `005`

## Goal

A host can set, change, and verify ClientPIN using protocol 1, obtain an encrypted `pinUvAuthToken`, and have MakeCredential/GetAssertion enforce `pinUvAuthParam`, with retry lockout proven by host tests and libfido2 checks.

## Invariants

From [000-constitution.md](000-constitution.md):

- ClientPIN protocol 1 only (`pinUvAuthProtocol = 1`): P-256 ECDH, KDF `SHA-256(Z)` over shared X coordinate, same 32-byte key used for AES-256-CBC and HMAC-SHA-256, zero 16-byte IV for protocol 1 encryption.
- `pin_hash = LEFT(SHA-256(PIN), 16)` stored in flash key `pin_hash`; PIN length 4..63 UTF-8 bytes; retries stored in `pin_retries`, initial 8, clamped at 0; lockout returns `CTAP2_ERR_PIN_BLOCKED` until reset.
- `pinUvAuthParam = LEFT(HMAC-SHA-256(pinUvAuthToken, signedMessage), 16)`; token is 32 random bytes in RAM, issued by `getPINToken`, invalidated by new token, setPIN, changePIN, and reset.
- GetInfo `options.clientPin` reflects persisted PIN state; key-agreement keypair is regenerated each boot; no PIN protocol 2.
- Modules: `src/ctap2/clientpin.c/.h`; integration edits in `ctap2/ctap2.c`, `ctap2/ctap2_make_credential.c`, `ctap2/ctap2_get_assertion.c`, `src/main.c`; tests `test_clientpin_*.cpp`, `test_pin_uv_auth.cpp`.

## Behavior

### Constants and public API (`ctap2/clientpin.h`)

```c
#define CLIENTPIN_PROTOCOL_1 1u
#define CLIENTPIN_SUB_GET_RETRIES       0x01u
#define CLIENTPIN_SUB_GET_KEY_AGREEMENT 0x02u
#define CLIENTPIN_SUB_SET_PIN           0x03u
#define CLIENTPIN_SUB_CHANGE_PIN        0x04u
#define CLIENTPIN_SUB_GET_PIN_TOKEN     0x05u

#define CLIENTPIN_SHARED_SECRET_LEN 32
#define CLIENTPIN_AES_KEY_LEN       32
#define CLIENTPIN_HMAC_KEY_LEN      32
#define CLIENTPIN_PIN_HASH_LEN      16
#define CLIENTPIN_PIN_RETRIES_MAX   8
#define CLIENTPIN_PIN_MIN_LEN       4
#define CLIENTPIN_PIN_MAX_LEN       63

enum { CLIENTPIN_OK = 0, CLIENTPIN_ERR = -1 };

int clientpin_init(void);
int clientpin_is_pin_set(void);
int clientpin_get_agreement_public(uint8_t pub[64]);
int clientpin_derive_shared_secret(const uint8_t peer_pub[64],
                                   uint8_t shared_secret[32], uint8_t aes_key[32],
                                   uint8_t hmac_key[32]);
int clientpin_verify_cbor_request(const uint8_t *params, size_t params_len, int64_t param_label,
                                  int64_t protocol_label, const uint8_t *signed_msg,
                                  size_t signed_msg_len);
int clientpin_handle(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len);
```

- Flash keys: `pin_hash` (16 bytes) and `pin_retries` (1 byte). `pin_is_set` reads an exact 16-byte `pin_hash`; `read_retries` defaults to 8 when key missing/invalid; `write_retries` persists one byte; `decrement_retries` clamps at 0 and returns remaining retries.
- `clientpin_init` clears in-RAM `s_pin_token`/valid flag, generates a fresh P-256 key-agreement keypair via `crypto_p256_keypair`, sets ready, returns `CLIENTPIN_OK` or `CLIENTPIN_ERR`; main calls it during boot and fails-blinks if not OK.
- `clientpin_is_pin_set` returns 1 iff valid `pin_hash` present; `clientpin_get_agreement_public` copies 64-byte x||y when ready or returns `CLIENTPIN_ERR`.
- `clientpin_derive_shared_secret` validates ready/non-NULL, computes `crypto_ecdh_p256` with stored private key and peer public key, takes first 32 bytes (shared point X), computes `shared_secret = SHA-256(X)` (protocol 1 KDF), copies the same 32 bytes into both `aes_key` and `hmac_key`, returns `CLIENTPIN_OK`; errors return `CLIENTPIN_ERR`.
- `clientpin_verify_cbor_request`:
  - If no PIN is set, returns `CTAP2_OK` without checking fields.
  - If `params` NULL/empty, returns `CTAP2_ERR_PIN_REQUIRED`.
  - Reads retries; flash error returns `CTAP1_ERR_INVALID_COMMAND`; retries 0 returns `CTAP2_ERR_PIN_BLOCKED`.
  - Parses CBOR map at `param_label` (byte string) and `protocol_label` (int64); malformed CBOR errors other than label-not-found return `CTAP2_ERR_INVALID_CBOR`; if either label missing/not readable returns `CTAP2_ERR_PIN_REQUIRED`.
  - Requires `protocol == 1`, `param_len == 16`, non-NULL param pointer, non-NULL signed message, and `s_pin_token_valid`; otherwise returns `CTAP2_ERR_PIN_AUTH_INVALID`.
  - Computes HMAC-SHA256 over `signed_msg` using 32-byte `s_pin_token` and compares first 16 bytes in constant time to `param`; mismatch returns `CTAP2_ERR_PIN_AUTH_INVALID`; match returns `CTAP2_OK`.
- `clientpin_handle`: requires non-NULL response and nonzero capacity (else `-1`); empty params → `CTAP2_ERR_MISSING_PARAMETER`; parses map keys `0x01` protocol uint and `0x02` subcommand uint (missing → `CTAP2_ERR_MISSING_PARAMETER`); protocol != 1 → `CTAP1_ERR_INVALID_COMMAND`; optional key `0x03` platform COSE_Key map parses `-2` x (32 bytes) and `-3` y (32 bytes) into peer public key (malformed → `CTAP2_ERR_MISSING_PARAMETER`, other CBOR errors → `CTAP2_ERR_INVALID_CBOR`); optional key `0x04` pinUvAuthParam bytes, `0x05` newPinEnc bytes, `0x06` pinHashEnc bytes with invalid type → `CTAP2_ERR_INVALID_CBOR`; unknown subcommand → `CTAP1_ERR_INVALID_COMMAND`; subcommands requiring a platform key without `0x03` → `CTAP2_ERR_MISSING_PARAMETER`.

### Subcommands

#### `getRetries` (`0x01`)

- Reads retries (default 8 when absent) and returns `CTAP2_OK` + CBOR map `{0x03: pinRetries}`; responses are genuinely encoded with `cbor_encoder` and capacity checked. Flash/read failure returns status-only `CTAP1_ERR_INVALID_COMMAND`.

#### `getKeyAgreement` (`0x02`)

- Requires ready state and response capacity ≥ 2; otherwise status-only `CTAP1_ERR_INVALID_COMMAND`.
- Returns `CTAP2_OK` + CBOR map `{0x01: COSE_Key}` where COSE_Key is map:
  - `1` (`kty`) = `2` (EC2)
  - `3` (`alg`) = `-25` (ECDH-ES + HKDF-256 identifier used for protocol 1 key agreement)
  - `-1` (`crv`) = `1` (P-256)
  - `-2` (`x`) = 32-byte big-endian coordinate from `s_ka_pub[0..31]`
  - `-3` (`y`) = 32-byte coordinate from `s_ka_pub[32..63]`
- Encoder failure or insufficient response capacity returns status-only `CTAP1_ERR_INVALID_COMMAND`.

#### `setPIN` (`0x03`)

- If PIN already set → status-only `CTAP2_ERR_NOT_ALLOWED`.
- Requires `newPinEnc` present with length 64 and non-NULL `pinUvAuthParam` (length checked by verify), else `CTAP2_ERR_MISSING_PARAMETER`.
- Derives shared secret/AES key/HMAC key from platform public key; failure → `CTAP2_ERR_PIN_AUTH_INVALID`.
- Verifies `pinUvAuthParam == LEFT(HMAC-SHA-256(hmac_key, newPinEnc), 16)`; failure → `CTAP2_ERR_PIN_AUTH_INVALID`.
- AES-256-CBC decrypts `newPinEnc` (64 bytes) with zero 16-byte IV; failure → `CTAP2_ERR_PIN_AUTH_INVALID`.
- Finds first zero byte: PIN length must be 4..63; no zero (length 64) or outside range → `CTAP2_ERR_PIN_AUTH_INVALID`.
- Stores `LEFT(SHA-256(PIN[:len]), 16)` under `pin_hash`, writes `pin_retries = 8`, invalidates any retained token, returns status-only `CTAP2_OK`; storage failure returns `CTAP1_ERR_INVALID_COMMAND`.

#### `changePIN` (`0x04`)

- If PIN not set → `CTAP2_ERR_NOT_ALLOWED`.
- Requires `newPinEnc` (64 bytes), `pinHashEnc` (16 bytes), non-NULL `pinUvAuthParam`; missing/wrong lengths → `CTAP2_ERR_MISSING_PARAMETER`.
- Reads retries; read failure → `CTAP1_ERR_INVALID_COMMAND`; retries 0 → `CTAP2_ERR_PIN_BLOCKED` with CBOR `{0x03: 0}`.
- Derives shared/AES/HMAC keys; verifies HMAC over `newPinEnc || pinHashEnc` (80 bytes); failure → `CTAP2_ERR_PIN_AUTH_INVALID`.
- Decrypts `pinHashEnc` with zero IV; compares constant-time to stored `pin_hash`; mismatch decrements retries (clamp 0): at 0 returns `CTAP2_ERR_PIN_BLOCKED` + `{0x03: 0}`, otherwise `CTAP2_ERR_PIN_INVALID` + `{0x03: remaining}`.
- Decrypts `newPinEnc`, validates zero-padded PIN length 4..63 (errors → `CTAP2_ERR_PIN_AUTH_INVALID`), stores new hash/retries 8, invalidates token, returns status-only `CTAP2_OK`.

#### `getPINToken` (`0x05`)

- If PIN not set → `CTAP2_ERR_NOT_ALLOWED`.
- Requires `pinHashEnc` exact 16 bytes else `CTAP2_ERR_MISSING_PARAMETER`.
- Reads retries; 0 → `CTAP2_ERR_PIN_BLOCKED` with `{0x03: 0}`; reads stored hash (failure `CTAP1_ERR_INVALID_COMMAND`); derives shared keys (failure `CTAP2_ERR_PIN_AUTH_INVALID`); decrypts `pinHashEnc` zero IV; mismatch decrements retries and returns `CTAP2_ERR_PIN_BLOCKED` (0) or `CTAP2_ERR_PIN_INVALID` with remaining retries map.
- On success invalidates old token, generates 32 random bytes, encrypts token with AES-256-CBC zero IV into 32-byte `enc_token`, stores token and valid flag, and returns `CTAP2_OK` + CBOR map `{0x02: enc_token}`; random/encrypt/encode failures return `CTAP1_ERR_INVALID_COMMAND`.

### PIN-gated CTAP2 commands and GetInfo

- `authenticatorClientPIN` (`0x06`) dispatch calls `clientpin_handle` and is added to `ctap2_handle_cbor`; clearing assertion cursor rules from `007` apply afterward.
- `handle_get_info` uses `clientpin_is_pin_set()` for `options.clientPin`, so it becomes `true` when `pin_hash` exists and `false` after reset (later spec) or before setPIN.
- `authenticatorMakeCredential`: after parsing/ES256 validation, if PIN is set, calls `clientpin_verify_cbor_request(params, params_len, 0x08, 0x09, client_data_hash, 32)`; any non-OK status is returned without creating a credential. When verification passes, set UV flag `0x04` in authData (flags bitwise `0x01 | 0x04 | 0x40` = `0x45`); PIN status errors propagate: missing fields → `CTAP2_ERR_PIN_REQUIRED` (`0x36`), protocol 2 or bad param/token → `CTAP2_ERR_PIN_AUTH_INVALID` (`0x33`), blocked retries → `CTAP2_ERR_PIN_BLOCKED` (`0x32`).
- `authenticatorGetAssertion`: when PIN is set, requires params keys `0x06` (`pinUvAuthParam`) and `0x07` (`pinUvAuthProtocol`) and verifies over 32-byte `clientDataHash` with the same status mapping; on success sets UV flag `0x04` in 37-byte authData (flags `0x01 | 0x04` when verified); missing PIN authorization returns before presence/counter increment.
- `test_pin_uv_auth.cpp` builds PIN token via setPIN/getPINToken, computes HMAC over CDH, and locks exact statuses and authData flags/lengths for MakeCredential and GetAssertion.

### Host tests

- `test_clientpin_key_agreement.cpp`: case `clientpin getKeyAgreement COSE_Key format` verifies protocol/subcommand request map, response map key `0x01` COSE_Key fields `kty=2`, `x/y` match stored agreement public key, `crv=1`, CBOR finish OK.
- `test_clientpin_shared_secret.cpp`: case `clientpin protocol 1 shared secret key lengths` verifies ECDH with platform key, `SHA-256(shared X)` equals derived shared secret, shared secret is 32 bytes and non-zero, AES and HMAC keys equal 32-byte shared secret.
- `test_clientpin_setpin.cpp`: case `clientpin setPIN persists and GetInfo clientPin becomes true` builds platform key, encrypts zero-padded PIN `"2468"` with AES-CBC zero IV, computes HMAC over 64-byte `newPinEnc`, sends protocol 1/subcommand/peer COSE/auth/newPinEnc, expects `resp_len == 1` and `CTAP2_OK`, `clientpin_is_pin_set() == 1`, GetInfo `clientPin == true`; repeating setPIN returns `CTAP2_ERR_NOT_ALLOWED`.
- `test_clientpin_changepin.cpp`:
  - `test_clientpin_retry_clamp` locks initial `getRetries` map `0x03 == 8`, setPIN `"2468"` OK, changePIN `"2468"`→`"1357"` OK with retries unchanged at 8 (successful change restores/keeps 8), eight failed changePIN attempts from `"2468"` to `"9999"` returning `CTAP2_ERR_PIN_INVALID` with retries 7..1 and eighth `CTAP2_ERR_PIN_BLOCKED` with retries 0, then correct changePIN still returns `CTAP2_ERR_PIN_BLOCKED` and retries 0; `getRetries` also returns 0.
  - `test_clientpin_get_pin_token` locks two consecutive getPINToken responses each decrypting to 32-byte token with AES-CBC zero IV, tokens differ, wrong PIN returns `CTAP2_ERR_PIN_INVALID` with retries 7 and `getRetries` 7.
- `test_pin_uv_auth.cpp`: case `test_pin_uv_auth_enforcement` locks MakeCredential no-PIN-auth → `CTAP2_ERR_PIN_REQUIRED`, bad HMAC → `CTAP2_ERR_PIN_AUTH_INVALID`, protocol 2 → `CTAP2_ERR_PIN_AUTH_INVALID`, good protocol 1 → `CTAP2_OK` with authData flags `0x45`, credential ID length 97/offset 55, and GetAssertion statuses with authData size 37 and flags `0x05`.

## Acceptance

- Host tests: `clientpin getKeyAgreement COSE_Key format`, `clientpin protocol 1 shared secret key lengths`, `clientpin setPIN persists and GetInfo clientPin becomes true`, `test_clientpin_retry_clamp`, `test_clientpin_get_pin_token`, `test_pin_uv_auth_enforcement` all pass under `make test` / `make quality`.
- Mid-spec human checkpoints: after setPIN, `fido2-token -I <dev>` shows `clientPin: true` and `pin retries: 8`; wrong PIN decrements retries; getPINToken issues a fresh token; MakeCredential/GetAssertion without `pinUvAuthParam` return `FIDO_ERR_PIN_REQUIRED` while valid token succeeds.
- Firmware: `make quality` stays green; `clientpin.c` is linked into the firmware target and `clientpin_init` runs at boot.

## Out of scope

- Resident keys, resident Assertion enumeration, `authenticatorGetNextAssertion`, and `authenticatorReset` (`007`).
- PIN protocol 2, biometric UV, credential management, large blobs, and extensions.
- Full public documentation (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 006.1 Key agreement and API skeleton — add `src/ctap2/clientpin.c`/`.h` constants, `clientpin_init`, agreement public getter, `getKeyAgreement` COSE_Key response, `CTAP2_CMD_CLIENT_PIN` dispatch case, and `tests/test_clientpin_key_agreement.cpp`; locked by `clientpin getKeyAgreement COSE_Key format`.
- [ ] 006.2 Protocol 1 shared secret — implement `clientpin_derive_shared_secret` with ECDH X coordinate + `SHA-256(Z)` and `tests/test_clientpin_shared_secret.cpp`; locked by `clientpin protocol 1 shared secret key lengths`.
- [ ] 006.3 setPIN and GetInfo state — implement `setPIN`, PIN hash/retries persistence, token invalidation, boot `clientpin_init` call, GetInfo `clientPin` state, and `tests/test_clientpin_setpin.cpp`; locked by `clientpin setPIN persists and GetInfo clientPin becomes true`.
- [ ] 006.4 Retries and changePIN — implement `getRetries`, `changePIN`, retry decrement/clamp, block at 0, and `tests/test_clientpin_changepin.cpp` case `test_clientpin_retry_clamp`; locked by that case.
- [ ] 006.5 PIN token issuance — implement `getPINToken` random 32-byte token generation, AES-CBC response encryption, token retention/invalidations, and `test_clientpin_get_pin_token` in `tests/test_clientpin_changepin.cpp`; locked by that case.
- [ ] 006.6 pinUvAuthParam enforcement — implement `clientpin_verify_cbor_request` and PIN checks/UV flag in MakeCredential and GetAssertion with `tests/test_pin_uv_auth.cpp`; locked by `test_pin_uv_auth_enforcement`.
