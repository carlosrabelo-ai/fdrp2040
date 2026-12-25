# 005 — CTAP2 core credentials

- Status: `specified`
- Depends on: `001`, `002`, `003`, `004`

## Goal

A host using libfido2 can run `fido2-token -I` after GetInfo lands, then register and assert a non-resident credential with `fido2-cred` and `fido2-assert` over `CTAPHID_CBOR` with QCBOR and packed self-attestation.

## Invariants

From [000-constitution.md](000-constitution.md):

- QCBOR `v1.7.1` is compiled into firmware and host tests with caller-owned static buffers and the fixed compile definitions (`USEFULBUF_DISABLE_ALL_FLOAT`, `QCBOR_DISABLE_PREFERRED_FLOAT`, `QCBOR_DISABLE_FLOAT_HW_USE`, `QCBOR_DISABLE_INDEFINITE_LENGTH_STRINGS`); no heap.
- `maxMsgSize` / `CTAPHID_MAX_MESSAGE` is 1200; versions advertised are only `FIDO_2_0` (no U2F advertisement).
- GetInfo options map includes `rk: true` capability, `up: true`, `clientPin` state; `pinUvAuthProtocols` is `[1]`.
- Non-resident credentials derive their P-256 key deterministically from the flash master key; registration writes no credential material to flash.
- Packed self-attestation uses the credential private key, `alg = -7` (ES256), no `x5c`; only ES256 is accepted in `pubKeyCredParams`.
- User presence is required for MakeCredential and GetAssertion; keep-alive `0x02` is armed during waits with 60 s timeout.
- Modules: `src/ctap2/cbor_helpers.c`, `src/ctap2/cbor_helpers.h`, `src/ctap2/provision.c`, `src/ctap2/provision.h`, `src/ctap2/ctap2.c`, `src/ctap2/ctap2.h`, `src/ctap2/ctap2_make_credential.c`, `src/ctap2/ctap2_make_credential.h`, `src/ctap2/ctap2_get_assertion.c`, `src/ctap2/ctap2_get_assertion.h`, `src/cred/credential.c`, `src/cred/credential.h`; host fakes from `004`.

## Behavior

### QCBOR build integration

- CMake firmware target includes QCBOR sources `third_party/qcbor/src/UsefulBuf.c`, `qcbor_encode.c`, `qcbor_decode.c`, `qcbor_err_to_str.c`, and `ieee754.c`, include directories `third_party/qcbor/inc` and `third_party/qcbor/src`, and the four `USEFULBUF`/`QCBOR` no-float/no-indefinite definitions listed in `000`.
- Host `.make/test.sh` compiles the same QCBOR sources and flags for `/qcbor/` and `/ctap2/` objects; the local checkout is present from `make setup` (`002`).

### CBOR helpers (`ctap2/cbor_helpers.h`, `.c`)

```c
enum { CBOR_HELPER_OK = 0, CBOR_HELPER_ERR = -1 };
typedef struct { QCBOREncodeContext ctx; } cbor_encoder_t;
typedef struct { QCBORDecodeContext ctx; } cbor_decoder_t;

int cbor_encoder_init(cbor_encoder_t *enc, uint8_t *buf, size_t cap);
void cbor_encoder_open_map(cbor_encoder_t *enc);
void cbor_encoder_close_map(cbor_encoder_t *enc);
void cbor_encoder_open_array_in_map(cbor_encoder_t *enc, int64_t label);
void cbor_encoder_close_array(cbor_encoder_t *enc);
void cbor_encoder_open_map_in_map(cbor_encoder_t *enc, int64_t label);
void cbor_encoder_add_text(cbor_encoder_t *enc, const char *text);
void cbor_encoder_add_uint(cbor_encoder_t *enc, uint64_t value);
void cbor_encoder_add_int(cbor_encoder_t *enc, int64_t value);
void cbor_encoder_add_uint_to_map(cbor_encoder_t *enc, int64_t label, uint64_t value);
void cbor_encoder_add_int_to_map(cbor_encoder_t *enc, int64_t label, int64_t value);
void cbor_encoder_add_int_to_map_sz(cbor_encoder_t *enc, const char *label, int64_t value);
void cbor_encoder_add_text_to_map(cbor_encoder_t *enc, int64_t label, const char *text);
void cbor_encoder_add_text_to_map_sz(cbor_encoder_t *enc, const char *label, const char *text);
void cbor_encoder_add_bytes_to_map(cbor_encoder_t *enc, int64_t label, const uint8_t *bytes,
                                   size_t len);
void cbor_encoder_add_bytes_to_map_sz(cbor_encoder_t *enc, const char *label,
                                      const uint8_t *bytes, size_t len);
void cbor_encoder_add_bool_to_map_sz(cbor_encoder_t *enc, const char *label, bool value);
int cbor_encoder_finish(cbor_encoder_t *enc, size_t *out_len);

int cbor_decoder_init(cbor_decoder_t *dec, const uint8_t *buf, size_t len);
int cbor_decoder_enter_map(cbor_decoder_t *dec);
int cbor_decoder_exit_map(cbor_decoder_t *dec);
int cbor_decoder_get_uint_in_map(cbor_decoder_t *dec, int64_t label, uint64_t *out);
int cbor_decoder_get_bytes_in_map(cbor_decoder_t *dec, int64_t label, const uint8_t **ptr,
                                  size_t *len);
int cbor_decoder_enter_array_in_map(cbor_decoder_t *dec, int64_t label);
int cbor_decoder_exit_array(cbor_decoder_t *dec);
int cbor_decoder_get_text(cbor_decoder_t *dec, const char **ptr, size_t *len);
int cbor_decoder_get_uint(cbor_decoder_t *dec, uint64_t *out);
int cbor_decoder_enter_map_in_map(cbor_decoder_t *dec, int64_t label);
int cbor_decoder_get_bool_in_map_sz(cbor_decoder_t *dec, const char *label, bool *out);
int cbor_decoder_finish(cbor_decoder_t *dec);
```

- Encoder init rejects NULL encoder/buffer or zero capacity. Helpers wrap QCBOR spiffy encode/decode calls; `cbor_encoder_finish` maps QCBOR errors to `CBOR_HELPER_ERR` and writes encoded length on success; decoder operations return `CBOR_HELPER_ERR` when QCBOR records an error; `cbor_decoder_get_bytes_in_map` and `get_text` return pointers/lengths into caller buffer; `cbor_decoder_finish` checks QCBOR finish; `cbor_decoder_get_bool_in_map_sz` reads text-keyed map members.
- `test_cbor_helpers.cpp` locks encoding/decoding a CTAP2-style GetInfo map with `0x01` array `["FIDO_2_0"]`, `0x03` 16-byte AAGUID, `0x04` map `{rk:false, up:true, clientPin:false}`, `0x05` uint 1200, `0x06` array `[1]`; helper finish returns OK and length <= 1200; second case verifies encoding into a 1-byte buffer returns `CBOR_HELPER_ERR`.

### Boot provisioning (`ctap2/provision.h`, `.c`)

```c
#define PROVISION_MASTER_KEY_LEN 32
#define PROVISION_AAGUID_LEN     16
enum { PROVISION_OK = 0, PROVISION_ERR = -1 };

int provision_ensure(void);
int provision_get_master_key(uint8_t out[PROVISION_MASTER_KEY_LEN]);
int provision_get_aaguid(uint8_t out[PROVISION_AAGUID_LEN]);
int provision_get_sign_count(uint32_t *out);
int provision_set_sign_count(uint32_t value);
int provision_reset(void);
```

- `provision_ensure` inspects flash keys `master_key` (32 bytes), `aaguid` (16), and `sign_count` (4 bytes LE); missing/wrong-length/wrong-format values are generated/persisted: random 32-byte master key, random 16-byte AAGUID, and sign count 0; existing valid values are preserved across boots and `ensure` is idempotent; any flash failure returns `PROVISION_ERR`.
- Getters validate non-NULL output and exact stored length; `provision_get_sign_count`/`set` encode/decode little-endian 4 bytes; `provision_reset` calls `flash_kv_format()` then `provision_ensure()`.
- Flash keys used by this workflow are exact names `master_key`, `aaguid`, `sign_count`.

### CTAP2 constants, dispatch, and GetInfo (`ctap2/ctap2.h`, `.c`)

```c
#define CTAP2_OK                        0x00u
#define CTAP1_ERR_INVALID_COMMAND       0x01u
#define CTAP2_ERR_INVALID_CBOR          0x12u
#define CTAP2_ERR_MISSING_PARAMETER     0x14u
#define CTAP2_ERR_UNSUPPORTED_ALGORITHM 0x26u
#define CTAP2_ERR_OPERATION_DENIED      0x27u
#define CTAP2_ERR_KEY_STORE_FULL        0x28u
#define CTAP2_ERR_UNSUPPORTED_OPTION    0x2Bu
#define CTAP2_ERR_NO_CREDENTIALS        0x2Eu
#define CTAP2_ERR_USER_ACTION_TIMEOUT   0x2Fu
#define CTAP2_ERR_NOT_ALLOWED           0x30u
#define CTAP2_ERR_PIN_INVALID           0x31u
#define CTAP2_ERR_PIN_BLOCKED           0x32u
#define CTAP2_ERR_PIN_AUTH_INVALID      0x33u
#define CTAP2_ERR_PIN_REQUIRED          0x36u

#define CTAP2_CMD_MAKE_CREDENTIAL     0x01u
#define CTAP2_CMD_GET_ASSERTION       0x02u
#define CTAP2_CMD_GET_INFO            0x04u
#define CTAP2_CMD_CLIENT_PIN          0x06u
#define CTAP2_CMD_RESET               0x07u
#define CTAP2_CMD_GET_NEXT_ASSERTION  0x08u

int ctap2_handle_cbor(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len);
```

- `ctap2_handle_cbor`: returns `-1` when response storage is invalid or capacity 0; empty/NULL request writes status-only `CTAP1_ERR_INVALID_COMMAND`; first request byte is command; for this spec dispatch implements `0x04` GetInfo, `0x01` MakeCredential, `0x02` GetAssertion, and returns `CTAP1_ERR_INVALID_COMMAND` for other/unknown commands. Response is always status byte plus optional CBOR; `*resp_len` is capacity on entry and response length on exit. Later specs add ClientPIN (`006`), Reset and GetNextAssertion (`007`) cases and cursor clearing on non-GetNext commands.
- `handle_get_info` requires response capacity >= 2 and valid stored AAGUID, else returns status-only `CTAP1_ERR_INVALID_COMMAND`; otherwise encodes CBOR map:
  - key `0x01`: array of text `"FIDO_2_0"` only (no `U2F_V2`);
  - key `0x03`: 16-byte AAGUID bytes;
  - key `0x04`: map `{"rk": true, "up": true, "clientPin": false}` for this spec (`006` makes `clientPin` reflect persisted PIN state via `clientpin_is_pin_set()`);
  - key `0x05`: uint `1200`;
  - key `0x06`: array `[1]`.
- `test_cbor_getinfo.cpp`: resets fake flash, initializes crypto/provision, sends only command byte `0x04`, expects return 0, `resp_len > 1`, `resp[0] == CTAP2_OK`, and decodes `FIDO_2_0`, provision AAGUID, `rk == true`, `up == true`, `clientPin == false`, `maxMsgSize == 1200`, `pinUvAuthProtocols == [1]`.

### Non-resident credential derivation (`cred/credential.h`, `.c`)

```c
#define CRED_VERSION          0x01u
#define CRED_RP_ID_HASH_LEN   32
#define CRED_NONCE_LEN        32
#define CRED_MAC_LEN          32
#define CRED_ID_LEN           (1u + 32u + 32u + 32u) /* 97 bytes */
enum { CRED_OK = 0, CRED_ERR = -1 };

int cred_derive_keypair(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                        const uint8_t nonce[32], uint8_t priv[32], uint8_t pub[64]);
int cred_build_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                  const uint8_t nonce[32], uint8_t cred_id[CRED_ID_LEN]);
int cred_verify_id(const uint8_t master_key[32], const uint8_t *cred_id, size_t cred_id_len,
                   const uint8_t *expected_rp_id_hash);
int cred_make_nonresident(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                          uint8_t cred_id[CRED_ID_LEN], uint8_t priv[32], uint8_t pub[64]);
int cred_derive_from_id(const uint8_t master_key[32], const uint8_t cred_id[CRED_ID_LEN],
                        uint8_t priv[32], uint8_t pub[64]);
```

- Credential ID layout (97 bytes): byte 0 `CRED_VERSION = 0x01`; bytes 1..32 `rpIdHash`; bytes 33..64 `nonce`; bytes 65..96 `HMAC-SHA256(master_key, version || rpIdHash || nonce)`.
- Private scalar derivation: `HMAC-SHA256(master_key, "cred" || rpIdHash || nonce)`; if `crypto_p256_public_from_private` rejects the scalar, append a little-endian uint32 counter 0..255 and retry `HMAC-SHA256(master_key, "cred" || rpIdHash || nonce || counter_le)`, returning `CRED_ERR` after 256 attempts or crypto failures. Public key is 64-byte x||y.
- `cred_verify_id` requires non-NULL master/cred, length exactly 97, version 1; if `expected_rp_id_hash` non-NULL must match bytes 1..32; recomputes ID and compares equal. `cred_derive_from_id` verifies ID then derives from embedded rpIdHash/nonce. `cred_make_nonresident` generates 32 random nonce bytes, builds ID, derives keypair.
- `test_cred_derive.cpp` locks deterministic ID/keypair, exact layout offsets, verify success with matching/NULL rp hash, failure on wrong rp hash/master, derive-from-ID match, and ECDSA sign/verify roundtrip.

### `authenticatorMakeCredential` (`0x01`, `ctap2_make_credential.c`)

- Inputs parsed from CBOR map: `0x01` clientDataHash must be 32-byte byte string; `0x02` rp map with non-empty text `"id"`; `0x03` user map with non-empty byte-string `"id"`, optional text `"name"` and `"displayName"`; `0x04` pubKeyCredParams must be array of maps and include `alg == -7` (ES256); `0x07` options map may include boolean `"rk"` (resident behavior in `007`; this spec implements non-resident default and rejects `rk:true` with `CTAP2_ERR_UNSUPPORTED_OPTION` until `007`).
- Errors: missing/invalid required fields → `CTAP2_ERR_MISSING_PARAMETER` (`0x14`); malformed CBOR/map structures → `CTAP2_ERR_INVALID_CBOR` (`0x12`); no ES256 → `CTAP2_ERR_UNSUPPORTED_ALGORITHM` (`0x26`); UP timeout → `CTAP2_ERR_USER_ACTION_TIMEOUT` (`0x2F`); missing master/AAGUID or crypto failures → `CTAP1_ERR_INVALID_COMMAND` (`0x01`).
- Flow: parse/validate; check ES256; (PIN enforcement added in `006`) arm keep-alive `0x02`, wait for presence up to 60 s, disarm; hash rpId with SHA-256; load master key/AAGUID; create non-resident credential ID (97 bytes), keypair; encode COSE_Key map `{1: 2 EC2, 3: -7 ES256, -1: 1 P-256, -2: x(32), -3: y(32)}`.
- Authenticator data: `rpIdHash(32)`, flags `0x01 UP | 0x40 AT` (UV added in `006`), big-endian sign count 0 (4 bytes), AAGUID(16), big-endian credential ID length (2), credential ID, COSE public key. Sign `SHA-256(authData || clientDataHash)` with credential private key via ECDSA P-256; convert r||s to ASN.1 DER SEQUENCE (strip leading zeros while keeping positive sign byte, reject seq length >127).
- Response map: `0x01` text `"packed"`, `0x02` authData bytes, `0x03` map `{"alg": -7, "sig": DER}`; no `x5c`; status byte `0x00`.

### `authenticatorGetAssertion` (`0x02`, `ctap2_get_assertion.c`)

- Inputs: `0x01` non-empty text rpId, `0x02` 32-byte clientDataHash; optional `0x03` allowList array of credential descriptor maps with `"id"` byte strings; options map optional (options such as `up` handled as always requiring presence).
- For this spec with allowList: iterate descriptors; match a 97-byte non-resident credential ID via `cred_verify_id(master_key, id, len, rpIdHash)` and derive keypair; first match wins. Invalid CBOR/derive failure → `CTAP2_ERR_INVALID_CBOR`; no matching allowed credential → `CTAP2_ERR_NO_CREDENTIALS`; no allowList → `CTAP2_ERR_NO_CREDENTIALS` until resident lookup in `007`.
- Flow: validate params/master; (PIN verification added in `006`); hash rpId; select credential; arm keep-alive, wait UP up to 60 s, disarm; increment global `sign_count` (uint32; reject at `0xffffffff`) and persist via `provision_set_sign_count`; build authData 37 bytes = rpIdHash(32) + flags `0x01 UP` (UV added in `006`) + big-endian sign count(4); sign `SHA-256(authData || clientDataHash)` with credential key and DER-encode signature.
- Response CBOR map: `0x01` credential descriptor `{"type":"public-key","id": cred_id}`; `0x02` authData bytes; `0x03` signature DER bytes. Resident user map/`numberOfCredentials`/cursor behavior added in `007`.

### U2F and status handling

- U2F/CTAP1 is not implemented: `CTAPHID_MSG` returns ISO7816 `0x6D00` from `003` and `U2F_V2` is absent from GetInfo.
- Every CBOR response starts with one status byte; success `0x00`; error responses are status-only length 1; status constants used are those listed above and in `000`.

## Acceptance

- Host tests: `cbor helpers encode and decode a CTAP2-style map` and `cbor helpers reject encode into an empty buffer` (`test_cbor_helpers.cpp`); `test_cbor_getinfo_roundtrip` (`test_cbor_getinfo.cpp`); `test_provision_persists_aaguid` (`test_provision.cpp`); `test_cred_derive_deterministic` (`test_cred_derive.cpp`).
- Mid-spec human checkpoint after GetInfo/provisioning: `fido2-token -I <dev>` reports versions including `FIDO_2_0`, `maxMsgSize` 1200, 16-byte AAGUID stable across a power cycle, options `rk: true`, `up: true`, `clientPin: false`, pin protocol 1.
- End human checkpoint (Milestone 3, non-resident): `fido2-token -I`, `fido2-cred` registration (with BOOTSEL presence) producing packed self-attestation, and `fido2-assert` verification succeed as described in `demos/milestone3_ctap2.md`; `make quality` is green.

## Out of scope

- ClientPIN protocol 1, PIN retries, PIN token, and `pinUvAuthParam` enforcement (`006`).
- Resident key slots, resident MakeCredential/GetAssertion paths, `authenticatorGetNextAssertion`, and `authenticatorReset` (`007`).
- Full public documentation (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 005.1 QCBOR firmware integration — add QCBOR source files/include paths/no-float/no-indefinite definitions to the CMake firmware target; locked by `make build`.
- [ ] 005.2 CBOR helper API — implement `src/ctap2/cbor_helpers.c`/`.h` and `tests/test_cbor_helpers.cpp`, extending host harness QCBOR flags as needed; locked by both CBOR helper cases.
- [ ] 005.3 Provisioning module — implement `src/ctap2/provision.c`/`.h` for `master_key`/`aaguid`/`sign_count` persistence and `tests/test_provision.cpp`; locked by `test_provision_persists_aaguid`.
- [ ] 005.4 CTAP2 dispatch and GetInfo — add `src/ctap2/ctap2.c`/`.h` status/command constants, dispatch, GetInfo response, and `tests/test_cbor_getinfo.cpp`; locked by `test_cbor_getinfo_roundtrip` and `make build`.
- [ ] 005.5 Non-resident credential module — implement `src/cred/credential.c`/`.h` ID layout, derivation fallback, verification, and `tests/test_cred_derive.cpp`; locked by `test_cred_derive_deterministic`.
- [ ] 005.6 MakeCredential non-resident — implement `src/ctap2/ctap2_make_credential.c` and `src/ctap2/ctap2_make_credential.h` with parsing, ES256 check, UP/keep-alive, packed self-attestation, DER signature, and response encoding; locked by `make build`, `make test`, and hardware `fido2-cred`.
- [ ] 005.7 GetAssertion non-resident — implement `src/ctap2/ctap2_get_assertion.c` and `src/ctap2/ctap2_get_assertion.h` with allowList selection, global sign counter persistence, UP/keep-alive, signature/authData response, plus dispatch cases; locked by hardware `fido2-assert` and `make quality`.
- [ ] 005.8 Milestone 3 demo — add `demos/milestone3_ctap2.md` documenting `fido2-token -I`, non-resident `fido2-cred`/`fido2-assert`, BOOTSEL presence, packed attestation, counter progression, and host test commands; locked by file content matching Acceptance.
