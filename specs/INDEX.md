# Spec index

**fdrp2040** (C/C++ firmware on Raspberry Pi Pico SDK for RP2040 — FIDO2/CTAP2 authenticator over USB HID) is defined by the specs in this directory. There is no checklist beside them.

Specs start as `draft`. Refine the text until it is stable. No source or test is added while a spec is `draft`.

When implementation opens, follow numeric order. One spec is `implementing` at a time. Inside it, implement the first unchecked task and stop. The next task starts only when work on it is opened. Prefer one git commit per task.

Task boxes live in the spec file, not here.

| Status | Meaning |
| --- | --- |
| `draft` | Text is in the tree and still being refined. Do not implement. |
| `specified` | Text is accepted. Still do not implement until it moves to `implementing`. |
| `implementing` | The one open spec. Its first unchecked task is the only work in progress. |
| `done` | Every task in that file is checked and its tests pass. |

## Order

`000` → `001` → `002` → `003` → `004` → `005` → `006` → `007` → `008`.

Gates:

- `001` establishes the Pico SDK CMake firmware skeleton, USB HID device identity, and a runnable `fdrp2040` build, including root `README*` stubs and `LICENSE` from the first commit. **Early check:** `make build`, flash UF2, device lists in `lsusb` / `fido2-token -L`.
- `002` provides the local dependency setup, build/test harness (`Makefile`, `.make/`, host Catch2 tests, `make quality`) before feature specs (`003`..). **Early check:** `make setup`, `make test`, and `make quality` without hardware.
- `003` delivers CTAPHID framing that passes `CTAPHID_INIT` and `CTAPHID_PING` (Milestone 1). **Early check:** `demos/ctaphid_ping.sh` (not `fido2-token -I` — GetInfo is in `005`).
- `004` delivers flash KV persistence, user presence/LED, boot self-test, and the crypto HAL (Milestone 2). **Early check:** host CRC/crypto vectors; hardware wink + boot self-test LED per `demos/milestone2_check.md`.
- `005` delivers QCBOR helpers, provisioning, `authenticatorGetInfo`, and non-resident MakeCredential/GetAssertion (Milestone 3). **Early check:** `fido2-token -I` after GetInfo, then `fido2-cred`/`fido2-assert`.
- `006` delivers `ClientPIN` protocol 1, retries, PIN token, and `pinUvAuthParam` enforcement. **Early check:** ClientPIN host tests and `fido2-token -I` `clientPin: true`.
- `007` delivers resident keys/Passkeys, GetNextAssertion enumeration, `authenticatorReset`, and the Milestone 4 conformance demo. **Early check:** resident/reset host tests and `demos/conformance.md`.
- Documentation (`008`) is the last numbered id; deep README content and `docs/` wait until code and tests for earlier specs exist. Bootstrap `README*` + `LICENSE` are already present from `001`.

### Early verification ladder

| After | Without hardware | With hardware |
| --- | --- | --- |
| `001` | `make build` → UF2/ELF | Flash; `fido2-token -L` / `lsusb` sees `fdrp2040 FIDO2 Key` |
| `002` | `make setup`, `make test`, `make quality` | `make flash` / local helper |
| `003` | CTAPHID host frame/channel tests | `demos/ctaphid_ping.sh` INIT+PING; optional WINK LED |
| `004` | CRC/SHA/HMAC/AES/P-256 host vectors | WINK + boot self-test LED; `demos/milestone2_check.md` |
| `005` (GetInfo tasks) | CBOR/GetInfo/provision host tests | `fido2-token -I` |
| `005` (done) | credential derive host tests | `fido2-cred` + `fido2-assert` non-resident |
| `006` | ClientPIN/PIN-auth host tests | PIN set/change/get token, PIN-gated make/assert |
| `007` | resident/reset host tests | resident Passkeys, enumeration, retry clamp, Reset |
| `008` | README/docs link and bilingual parity checks + `make quality` | Follow `docs/building.md` → `demos/conformance.md` |

## Specs

| Id | Status | Depends on | Spec |
| --- | --- | --- | --- |
| 000 | `specified` | none | [Constitution](000-constitution.md) |
| 001 | `specified` | 000 | [Foundation](001-foundation.md) |
| 002 | `specified` | 001 | [Test infrastructure](002-test-infrastructure.md) |
| 003 | `specified` | 001, 002 | [CTAPHID transport](003-ctaphid-transport.md) |
| 004 | `specified` | 001, 002, 003 | [Flash KV, user presence, and crypto HAL](004-flash-kv-up-crypto.md) |
| 005 | `specified` | 001, 002, 003, 004 | [CTAP2 core credentials](005-ctap2-core.md) |
| 006 | `specified` | 001, 002, 003, 004, 005 | [ClientPIN protocol 1](006-clientpin.md) |
| 007 | `specified` | 001, 002, 003, 004, 005, 006 | [Resident keys and Reset](007-resident-keys-reset.md) |
| 008 | `specified` | 001, 002, 003, 004, 005, 006, 007 | [Documentation](008-documentation.md) |
