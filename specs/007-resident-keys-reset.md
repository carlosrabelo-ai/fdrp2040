# 007 — Resident keys and Reset

- Status: `specified`
- Depends on: `001`, `002`, `003`, `004`, `005`, `006`

## Goal

A host can create discoverable resident Passkeys (`rk: true`), enumerate multiple resident credentials with `authenticatorGetNextAssertion`, reset the authenticator within the post-boot presence window, and validate the full Milestone 4 flow with libfido2 using `demos/conformance.md`.

## Invariants

From [000-constitution.md](000-constitution.md):

- Resident slots are fixed at 8 (`rk_0`..`rk_7`), each a 247-byte `flash_kv` value; per-record layout is 32-byte rpIdHash, 32-byte credential ID, truncated user metadata, 64-byte public key, 32-byte encrypted private seed, 16-byte IV, 4-byte LE sign count.
- User metadata caps: user id 32 bytes, user name 16 bytes, display name 16 bytes; truncation occurs at registration; credential ID is 32 random bytes; private seed is P-256 scalar encrypted with AES-256-CBC key `HMAC-SHA256(master_key, "rk-wrap")[0..31]` and per-slot random IV; decryption verifies derived public key equals stored public key.
- Resident assertions increment the credential's own per-slot counter; non-resident assertions continue to increment the global `sign_count`; overflow guards reject at `0xffffffff`.
- `authenticatorReset` is allowed only when `up_millis_since_boot() <= 10000`, requires user presence, calls `provision_reset` (flash format + fresh `master_key`/`aaguid`/`sign_count`), reinitializes ClientPIN state, and wipes all resident slots.
- `authenticatorGetNextAssertion` cursor is short-lived: active only after a GetAssertion response with `numberOfCredentials > 1`; any other CTAP2 command clears it; exhaustion clears it and returns `CTAP2_ERR_NO_CREDENTIALS`; calling with no active cursor returns `CTAP2_ERR_NOT_ALLOWED`.
- Modules: `src/cred/resident.c`, `src/cred/resident.h`, resident integration in `ctap2_make_credential.c`, `ctap2_make_credential.h`, `ctap2_get_assertion.c`, `ctap2_get_assertion.h`, `ctap2.c`, `ctap2.h`, `ctap2_reset.c`, `ctap2_reset.h`; tests `test_make_credential.cpp`, `test_reset.cpp`.

## Behavior

### Resident storage API (`cred/resident.h`, `.c`)

```c
#define RESIDENT_MAX_SLOTS        8u
#define RESIDENT_CRED_ID_LEN      32u
#define RESIDENT_USER_ID_MAX      32u
#define RESIDENT_USER_NAME_MAX    16u
#define RESIDENT_USER_DISPLAY_MAX 16u
#define RESIDENT_RECORD_LEN       247u

enum {
    RESIDENT_OK = 0,
    RESIDENT_ERR = -1,
    RESIDENT_ERR_FULL = -2,
    RESIDENT_ERR_NOT_FOUND = -3,
    RESIDENT_ERR_CORRUPT = -4,
};

typedef struct {
    uint8_t rp_id_hash[32];
    uint8_t cred_id[32];
    uint8_t user_id[32];
    size_t user_id_len;
    char user_name[17];
    size_t user_name_len;
    char user_display_name[17];
    size_t user_display_len;
    uint8_t public_key[64];
    uint32_t sign_count;
} resident_credential_t;

int resident_store_new(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                       const uint8_t *user_id, size_t user_id_len,
                       const uint8_t *user_name, size_t user_name_len,
                       const uint8_t *user_display_name, size_t user_display_name_len,
                       uint8_t cred_id_out[32], uint8_t pub_out[64], uint8_t priv_out[32]);
int resident_find_by_cred_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                             const uint8_t *cred_id, size_t cred_id_len, int *slot_out,
                             resident_credential_t *entry_out, uint8_t priv_out[32]);
int resident_find_by_rp(const uint8_t master_key[32], const uint8_t rp_id_hash[32], int start_slot,
                        int *slot_out, resident_credential_t *entry_out, uint8_t priv_out[32]);
int resident_count_by_rp(const uint8_t rp_id_hash[32]);
int resident_increment_counter(int slot, uint32_t *new_count_out);
```

**Record layout (`RESIDENT_RECORD_LEN = 247`):**

| Offset | Length | Field |
| --- | --- | --- |
| 0 | 32 | `rp_id_hash` |
| 32 | 32 | `cred_id` (random) |
| 64 | 1 | `user_id_len` (≤32) |
| 65 | 32 | `user_id` bytes (remaining zeroed; storage truncated to 32) |
| 97 | 1 | `user_name_len` (≤16) |
| 98 | 16 | `user_name` bytes (storage truncated to 16) |
| 114 | 1 | `user_display_len` (≤16) |
| 115 | 16 | `user_display_name` bytes (storage truncated to 16) |
| 131 | 64 | `public_key` x\|\|y |
| 195 | 32 | `enc_priv` AES-256-CBC encrypted private scalar |
| 227 | 16 | `iv` random per-slot IV |
| 243 | 4 | `sign_count` uint32 little-endian |

- Slot keys are `rk_0`..`rk_7`; `resident_store_new` validates master/rp/output pointers and non-NULL metadata pointers when nonzero length; finds first missing slot via `flash_kv_get` (all slots present → `RESIDENT_ERR_FULL`; corrupt/error existing → `RESIDENT_ERR_CORRUPT`); generates random 32-byte credential ID and fresh P-256 keypair; derives wrap key `HMAC-SHA256(master_key, "rk-wrap")`; generates random 16-byte IV; AES-256-CBC encrypts 32-byte private scalar; truncates metadata to caps; writes packed record with sign count 0; stores under `rk_N`; returns public/private outputs and clears temporary private scalar; storage/crypto failure returns `RESIDENT_ERR`.
- Parsing rejects slot length > caps or wrong flash status/length as corrupt; decrypts `enc_priv` with wrap key/IV and verifies `crypto_p256_public_from_private(priv) == entry.public_key`, otherwise `RESIDENT_ERR_CORRUPT`.
- `resident_find_by_cred_id` scans slots 0..7, loads valid slots, matches `rp_id_hash` and exact 32-byte credential ID; returns `RESIDENT_OK` with slot/entry/private key or `RESIDENT_ERR_NOT_FOUND`; corrupt/not-found slots are skipped.
- `resident_find_by_rp` scans from `start_slot` through 7, returns first valid slot matching `rp_id_hash`; requires start_slot ≥ 0; returns `RESIDENT_ERR_NOT_FOUND` if none.
- `resident_count_by_rp` counts raw slots whose first 32 bytes equal rpIdHash (corrupt/unreadable slots not counted).
- `resident_increment_counter` validates slot/new_count pointer, reads raw record, rejects count `0xffffffff` with `RESIDENT_ERR`, increments in little-endian, writes updated record, returns new count or `RESIDENT_ERR`.

### MakeCredential resident path (`ctap2_make_credential.c`)

- When options map has `"rk": true`, after ES256 validation, optional PIN verification, and user presence, load master key/AAGUID and call `resident_store_new` with rpIdHash, user id/name/displayName from the user map:
  - `RESIDENT_ERR_FULL` → status-only `CTAP2_ERR_KEY_STORE_FULL` (`0x28`);
  - other resident errors → `CTAP1_ERR_INVALID_COMMAND` (`0x01`);
  - success uses 32-byte returned credential ID and generated public key; authData AT flag and response packed self-attestation are identical in shape to `005` (packed map `0x01`, authData `0x02`, attStmt `{"alg": -7, "sig": DER}`), with `cred_id_len = 32`.
- Non-resident path (97-byte ID) is unchanged; options map is absent or `"rk": false`.

### GetAssertion resident lookup and GetNextAssertion (`ctap2_get_assertion.c`)

- `ctap2_get_assertion` clears the assertion cursor at entry; validates rpId text and 32-byte clientDataHash; loads master key; when PIN is set performs `006` request verification with labels `0x06`/`0x07` over clientDataHash; computes rpIdHash.
- AllowList path: iterate descriptor maps in order; for each `"id"` byte string, first try `resident_find_by_cred_id(master_key, rpIdHash, id, len, ...)`; if matched select resident slot; otherwise if id length 97 and `cred_verify_id(..., expected rpIdHash)==CRED_OK`, derive non-resident keypair selecting non-resident; first match wins; malformed array/map → `CTAP2_ERR_INVALID_CBOR`; no match → `CTAP2_ERR_NO_CREDENTIALS`.
- No-allowList path: search resident slots by rpIdHash (`resident_find_by_rp(..., start=0)`); if none → `CTAP2_ERR_NO_CREDENTIALS`; select first resident slot and compute `resident_count = max(1, resident_count_by_rp(rpIdHash))`.
- Presence/counter/signature: arm keep-alive `0x02`, wait for presence up to 60 s, disarm (timeout → `CTAP2_ERR_USER_ACTION_TIMEOUT`); resident selection increments that slot's counter via `resident_increment_counter`; non-resident selection increments/persists global `provision` sign_count (overflow/error → `CTAP1_ERR_INVALID_COMMAND`).
- Response authData is 37 bytes: rpIdHash(32) + flags `0x01 UP` plus `0x04 UV` iff PIN verified + big-endian counter(4); signature is DER ECDSA over SHA-256(authData || clientDataHash). Response map keys: `0x01` credential descriptor `{"type":"public-key","id":cred_id}`; `0x02` authData bytes; `0x03` signature DER; `0x04` user map only for resident selection with `"id"` bytes, `"name"` text, `"displayName"` text; `0x05` uint `numberOfCredentials` only when no allowList, resident selected, and count > 1.
- If `numberOfCredentials > 1`, activate `s_cursor` storing rpIdHash, clientDataHash, flags, and `next_slot = selected_slot + 1`.
- `ctap2_get_next_assertion` (dispatch command `0x08`):
  - if no active cursor → status-only `CTAP2_ERR_NOT_ALLOWED` (`0x30`);
  - load master key (failure clears cursor and returns `CTAP1_ERR_INVALID_COMMAND`);
  - find next resident slot for stored rpIdHash from `next_slot` (none → clear cursor, return `CTAP2_ERR_NO_CREDENTIALS`);
  - increment that slot's counter; encode assertion response with stored rpIdHash/clientDataHash/flags, selected resident user map, no `numberOfCredentials` field; advance `next_slot = slot + 1`;
  - responses after the last slot return `NO_CREDENTIALS` and clear the cursor, so a following GetNextAssertion returns `NOT_ALLOWED`.
- `ctap2_handle_cbor` for any command other than `CTAP2_CMD_GET_NEXT_ASSERTION` calls `ctap2_get_assertion_clear_cursor()` before dispatch; it adds dispatch cases for `CTAP2_CMD_RESET` (`ctap2_reset`) and `CTAP2_CMD_GET_NEXT_ASSERTION` (`ctap2_get_next_assertion`).

### Reset (`ctap2_reset.c/.h`)

- `int ctap2_reset(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len);` ignores payload parameters; response status only.
- Checks `now = up_millis_since_boot()`: if `now > 10000` (`RESET_WINDOW_MS`), return status-only `CTAP2_ERR_NOT_ALLOWED` (`0x30`) without changing state.
- Computes `remaining = 10000 - now`; if remaining is 0 checks current debounced button state; otherwise arms keep-alive `0x02`, calls `up_wait_for_present(remaining)`, disarms. No presence → `CTAP2_ERR_NOT_ALLOWED`.
- Presence confirmed: `provision_reset()` (flash KV format + fresh master key/AAGUID/sign_count) failure → `CTAP1_ERR_INVALID_COMMAND`; `clientpin_init()` failure → `CTAP1_ERR_INVALID_COMMAND`; success → status-only `CTAP2_OK`.
- `provision_reset` wipes PIN hash/retries and all `rk_*` slots through region format; `clientpin_init` clears retained token and generates fresh key-agreement keypair.

### Milestone 4 conformance demo (`demos/conformance.md`)

- Targets libfido2 1.15.0 command syntax; documents prerequisites (`make quality`, flash, `fido2-token`/`fido2-cred`/`fido2-assert`, `DEV="$(fido2-token -L | cut -d: -f1)"`), expected GetInfo (`caps: 0x05` for WINK\|CBOR, versions include `FIDO_2_0`, options `rk: true`, `up: true`, `clientPin: false` initially, `maxMsgSize: 1200`, pin protocol 1).
- Steps: set PIN (`fido2-token -S`) → verify `clientPin: true` and retries 8; change PIN (`-C`) → verify retries 8; non-resident `fido2-cred -M` with PIN prompt and `-v` assertion; resident `fido2-cred -M -r` with `/tmp/rk_cred_param` and `fido2-assert -G -r -v` without credential ID; two resident credentials enumeration shape (`numberOfCredentials`, five-line assertion output, `fido2-assert` fetches remaining via GetNextAssertion); bad-PIN retry clamp loop showing `FIDO_ERR_PIN_INVALID` and retries decrementing to `FIDO_ERR_PIN_BLOCKED`/0; reset by power-cycle then `fido2-token -R "$DEV"` within 10 seconds plus BOOTSEL press, verifying new AAGUID, `clientPin: false`, retries 8, `rk: true`.
- Notes: `fido2-token -L -r`/`-I -c`/`-D` require CTAP 2.1 credential management and are not advertised; U2F/CTAP1 absent (`CTAPHID_MSG` `0x6D00`); 8 resident slots; user id 32 bytes, name/display 16 bytes; reset window expiry returns `FIDO_ERR_NOT_ALLOWED` (power-cycle and retry). Dry-run notes reference host coverage.

## Acceptance

- Host tests:
  - `test_make_credential.cpp`: `test_rk_slot_alloc` — resident MakeCredential returns `CTAP2_OK`, authData size ≥ 55 + 32, AT flag, credential ID length 32 at offset 55, `resident_find_by_cred_id` returns slot 0 with `"user"`/`"Test User"` metadata, and two RP-only GetAssertions return authData 37 bytes with UP flag and counters 1 then 2.
  - `test_make_credential.cpp`: `test_rk_enumeration` — two resident credentials for `"example.com"` with distinct IDs; first RP-only GetAssertion returns `numberOfCredentials == 2` and first credential ID; `CTAP2_CMD_GET_NEXT_ASSERTION` returns the second credential ID with authData 37 bytes/UP flag; next returns `CTAP2_ERR_NO_CREDENTIALS`; following returns `CTAP2_ERR_NOT_ALLOWED`.
  - `test_reset.cpp`: `test_reset_window` — reset denied at `millis=10001` with presence and at `millis=5000` without presence (both `CTAP2_ERR_NOT_ALLOWED`, AAGUID unchanged); at `millis=5000` with presence returns `CTAP2_OK`, master key and AAGUID change, `provision_get_sign_count == 0`, `clientpin_is_pin_set == 0`, `resident_count_by_rp == 0`.
- Firmware: `make quality` stays green; `make build` includes `resident.c` and `ctap2_reset.c`.
- Human checkpoint (Milestone 4): follow `demos/conformance.md` on hardware — set/change PIN, create resident credential, assert with PIN and resident enumeration, observe retry clamp, and reset within 10 s of boot with BOOTSEL press; GetInfo shows new AAGUID and cleared PIN/slots.

## Out of scope

- Additional PIN protocols, biometric UV, credential management commands, large blobs, and extensions.
- Full public documentation (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 007.1 Resident slot storage — implement `src/cred/resident.c`/`.h` with 8 slots, 247-byte record layout, encrypted private seeds, wrap key, slot scan/find/count/counter, and add it to CMake; locked by `make build` and host test compilation.
- [ ] 007.2 Resident MakeCredential and GetAssertion selection — implement `options.rk=true` storage/response in `ctap2_make_credential.c`, resident allowList lookup and RP-only GetAssertion selection/response in `ctap2_get_assertion.c`, and add `test_rk_slot_alloc` to `fdrp2040/tests/test_make_credential.cpp`; locked by that test.
- [ ] 007.3 Resident enumeration — implement `authenticatorGetNextAssertion`, multi-credential `numberOfCredentials`, cursor lifecycle, and `test_rk_enumeration`; locked by that case.
- [ ] 007.4 Reset command — implement `src/ctap2/ctap2_reset.c` and `src/ctap2/ctap2_reset.h`, dispatch case and cursor clearing rules, boot-window/presence gating, provision/clientpin reinitialization, and `tests/test_reset.cpp`; locked by `test_reset_window`.
- [ ] 007.5 Conformance demo — add `demos/conformance.md` with libfido2 1.15.0 PIN, resident credential, assertion/enumeration, retry-clamp, and reset steps plus scope/limits notes; locked by file content matching Acceptance and hardware run.
