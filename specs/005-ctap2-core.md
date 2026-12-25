# 005 — CTAP2 core credentials

- Status: `done`
- Depends on: `001`, `002`, `003`, `004`

## Goal

A host using libfido2 can run `fido2-token -I` after GetInfo lands, then register a non-resident credential with `fido2-cred` and authenticate with `fido2-assert`, all over `CTAPHID_CBOR` with QCBOR and packed self-attestation.

## Invariants

From [000-constitution.md](000-constitution.md):

- QCBOR with static/stack buffers only; `maxMsgSize` = 1200.
- Versions advertised: `FIDO_2_0`.
- Options include `rk`, `up`, `clientPin` (PIN unimplemented until `006`; option map reflects state).
- `pinUvAuthProtocols` = `[1]`.
- Non-resident credentials derive private keys via HMAC-SHA256 from the flash master key (no flash write per registration).
- Self-attestation format: `packed`.
- Modules: `src/ctap2/*`, `src/cred/credential.*`, `third_party/qcbor/`.
- User presence required for MakeCredential and GetAssertion when `up` is requested/required.
- Early verification: `fido2-token -I` becomes the hardware checkpoint as soon as GetInfo and provisioning tasks complete — before MakeCredential.

## Behavior

### QCBOR integration

- Fetch QCBOR into the local git-ignored `third_party/qcbor/` checkout via `make setup` and compile into the firmware target with allocator-free configuration (no `malloc` hooks).
- `cbor_helpers` provides encode/decode of CTAP2 maps using caller-provided fixed buffers (`uint8_t buf[CTAPHID_MAX_MESSAGE]`).

### Boot provisioning

On first boot (empty flash KV):

1. `crypto_random` generates 32-byte `master_key` and 16-byte `aaguid`.
2. Store both via `flash_kv_set`.
3. Initialize `sign_count` to 0 if absent.
4. Subsequent boots load them; never regenerate unless `authenticatorReset` (`006`).

### `authenticatorGetInfo` (`0x04`)

Response CBOR map (canonical encoding) includes at least:

| Key | Value |
| --- | --- |
| `versions` (0x01) | array of text strings: `FIDO_2_0` |
| `aaguid` (0x03) | 16-byte bstr from flash |
| `options` (0x04) | map: `rk` (false until `006` enables resident keys; then true as capability), `up` (true), `clientPin` (false until a PIN is set in `006`) |
| `maxMsgSize` (0x05) | unsigned 1200 |
| `pinUvAuthProtocols` (0x06) | array `[1]` |

Command byte `0x04` with empty parameters succeeds with CTAP2 status `0x00` followed by the map.

After GetInfo works, CTAPHID CBOR no longer returns the `003` stub `0x01` for command `0x04`.

### Credential ID (non-resident)

Exact binary layout (normative for fdrp2040):

```text
offset 0     : uint8  version = 0x01
offset 1..32 : rpIdHash
offset 33..64: nonce (32 random bytes)
offset 65..96: hmac_tag = HMAC-SHA256(master_key, version||rpIdHash||nonce)[0..31]
```

Private key material:

```text
priv = HMAC-SHA256(master_key, "cred" || rpIdHash || nonce)[0..31]
```

interpreted as a P-256 scalar (reduce/clamp per micro-ecc expectations; if invalid, derive with a uint32 counter suffix until valid — algorithm documented in `credential.c`).

Public key is generated from `priv` via micro-ecc.

### `authenticatorMakeCredential` (`0x01`) — non-resident

Required inputs (CBOR map): `clientDataHash`, `rp`, `user`, `pubKeyCredParams` (must include ES256 / alg `-7`), optional `excludeList`, `options`.

Behavior:

1. Validate parameters; unsupported alg → `CTAP2_ERR_UNSUPPORTED_ALGORITHM` (`0x26`).
2. Enforce user presence via `up_wait_for_present` (CTAPHID keep-alive status `0x02`).
3. If `options.rk` is true, return `CTAP2_ERR_UNSUPPORTED_OPTION` (`0x2B`) in this spec (`006` replaces this with resident-key storage).
4. Create non-resident credential ID as above; produce authenticator data with UP bit set, attested credential data including AAGUID, credential ID, and COSE_Key (EC2 P-256).
5. Sign `authenticatorData || clientDataHash` with the credential private key (ECDSA P-256; packed self-attestation `sig`).
6. Attestation statement `fmt` = `packed`, `attStmt` with `alg` = `-7` and `sig` by the **credential key**; no x5c chain.

### `authenticatorGetAssertion` (`0x02`)

Required inputs: `rpId`, `clientDataHash`, optional `allowList`, `options`.

Behavior:

1. Compute `rpIdHash = SHA-256(rpId)`.
2. If `allowList` present, locate the first supported non-resident credential ID that verifies MAC and `rpIdHash`.
3. If no allowList and no resident keys yet, return `CTAP2_ERR_NO_CREDENTIALS` (`0x2E`).
4. Require user presence (keep-alive status `0x02`).
5. Load global `sign_count` from flash KV, increment by 1, persist, and place the new value in authenticator data.
6. Sign `authenticatorData || clientDataHash` with the credential private key.
7. Response includes `credential`, `authData`, `signature`, and optional fields as applicable.

### CTAP2 status byte

Every CBOR response begins with a 1-byte CTAP2 status then optional CBOR. Success is `0x00`.

| Name | Code |
| --- | --- |
| `CTAP2_OK` | `0x00` |
| `CTAP1_ERR_INVALID_COMMAND` | `0x01` |
| `CTAP2_ERR_INVALID_CBOR` | `0x12` |
| `CTAP2_ERR_MISSING_PARAMETER` | `0x14` |
| `CTAP2_ERR_UNSUPPORTED_ALGORITHM` | `0x26` |
| `CTAP2_ERR_OPERATION_DENIED` | `0x27` |
| `CTAP2_ERR_UNSUPPORTED_OPTION` | `0x2B` |
| `CTAP2_ERR_NO_CREDENTIALS` | `0x2E` |
| `CTAP2_ERR_USER_ACTION_TIMEOUT` | `0x2F` |

### U2F (`CTAPHID_MSG`) — not supported

U2F/CTAP1 is not implemented; `CTAPHID_MSG` always returns ISO7816 `0x6D00`, and `U2F_V2` is not advertised in GetInfo. Milestone 3 Acceptance focuses on CTAP2 libfido2 flows.

### Dispatch

```c
int ctap2_handle_cbor(const uint8_t *req, size_t req_len,
                      uint8_t *resp, size_t *resp_len);
```

switches on `req[0]` and fills `resp`. CTAPHID CBOR calls this after reassembly.

## Acceptance

- Host tests:
  - `test_cbor_getinfo_roundtrip`
  - `test_provision_persists_aaguid`
  - `test_cred_derive_deterministic`
  - `test_make_credential_reject_rk` (historical; replaced by `test_rk_slot_alloc` when `006` enables resident keys)
- **Mid-spec human checkpoint (after GetInfo + provisioning tasks):** `fido2-token -I <dev>` shows versions including `FIDO_2_0`, `maxMsgSize` 1200, and a stable AAGUID across reboot. This is the first time `-I` is required to succeed.
- **End human checkpoint (Milestone 3):**
  - `fido2-cred` creates a non-resident credential with user touch
  - `fido2-assert` produces a valid assertion for that credential
- `make quality` remains green.

## Out of scope

- `authenticatorClientPIN`, resident Passkeys, `authenticatorReset` (`006`).
- Full public documentation (`007`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [x] 005.1 Fetch QCBOR — fetch local `third_party/qcbor` checkout via `make setup` and add it to the firmware build with static-buffer usage; locked by `make build`.
- [x] 005.2 CBOR helpers — add encode/decode helpers with fixed buffers; locked by a host helper unit test compiled into `make test`.
- [x] 005.3 Master key and AAGUID provisioning — on first boot generate and persist `master_key`, `aaguid`, and `sign_count`; locked by `test_provision_persists_aaguid` (fake flash) and `make build`.
- [x] 005.4 GetInfo — implement CTAP2 dispatch for `0x04` and wire CTAPHID CBOR; locked by `test_cbor_getinfo_roundtrip` and hardware `fido2-token -I` (mid-spec checkpoint).
- [x] 005.5 Credential derivation — implement non-resident credential ID layout and HMAC key derivation; locked by `test_cred_derive_deterministic`.
- [x] 005.6 MakeCredential non-resident — implement `0x01` with UP, packed self-attestation, rk rejected; locked by `test_make_credential_reject_rk` and hardware `fido2-cred`.
- [x] 005.7 GetAssertion — implement `0x02` with allowList, global `sign_count`, UP, and signature; locked by hardware `fido2-assert` and `make quality`.
- [x] 005.8 Milestone 3 demo notes — add `demos/milestone3_ctap2.md` listing `fido2-token -I`, `fido2-cred`, and `fido2-assert` commands; locked by file presence matching Acceptance.
