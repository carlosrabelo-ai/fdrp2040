# Spec index

**fdrp2040** (C/C++ firmware on Raspberry Pi Pico SDK for RP2040 — FIDO2/CTAP2 and U2F/CTAP1 authenticator over USB HID) is defined by the specs in this directory. There is no checklist beside them.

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

`000` → `001` → `002` → `003` → `004` → `005` → `006` → `007`.

Gates:

- `001` establishes the Pico SDK CMake firmware skeleton, USB HID device identity, and a runnable `fdrp2040` binary, including root `README*` stub and `LICENSE` from the first commit. **Early check:** `make build`, flash UF2, device lists in `lsusb` / `fido2-token -L`.
- `002` provides the build and test harness (`Makefile`, `.make/`, host unit tests, `make quality`) before feature specs (`003`..). **Early check:** `make test` and `make quality` without hardware.
- `003` delivers CTAPHID framing that passes `CTAPHID_INIT` and `CTAPHID_PING` (Milestone 1). **Early check:** `demos/ctaphid_ping.sh` (not `fido2-token -I` — that needs GetInfo in `005`).
- `004` delivers flash KV persistence, user-presence input, and the crypto HAL (Milestone 2). **Early check:** host crypto/CRC vectors; hardware wink + boot self-test LED per `demos/milestone2_check.md`.
- `005` delivers QCBOR-backed `authenticatorGetInfo`, then non-resident `MakeCredential` / `GetAssertion` (Milestone 3). **Early check:** `fido2-token -I` as soon as GetInfo ships (before MakeCredential).
- `006` delivers `ClientPIN`, resident keys, `Reset`, and libfido2 conformance checks (Milestone 4).
- Documentation (`007`) is the last numbered id; deep README content and `docs/` wait until code and tests for earlier specs exist. The bootstrap `README*` + `LICENSE` are already present from `001`.

### Early verification ladder

| After | Without hardware | With hardware |
| --- | --- | --- |
| `001` | `make build` → UF2/ELF | Flash; `fido2-token -L` / `lsusb` sees `fdrp2040 FIDO2 Key` |
| `002` | `make test`, `make quality` | `make flash` helper |
| `003` | CTAPHID host frame tests | `demos/ctaphid_ping.sh` INIT+PING; optional WINK LED |
| `004` | CRC/SHA/HMAC host vectors | WINK + boot self-test LED; see `demos/milestone2_check.md` |
| `005` (GetInfo tasks) | CBOR GetInfo host tests | `fido2-token -I` |
| `005` (done) | credential derive host tests | `fido2-cred` + `fido2-assert` |
| `006` | PIN/rk/reset logic tests | PIN, resident creds, Reset window |

## Specs

| Id | Status | Depends on | Spec |
| --- | --- | --- | --- |
| 000 | `done` | none | [Constitution](000-constitution.md) |
| 001 | `implementing` | 000 | [Foundation](001-foundation.md) |
| 002 | `specified` | 001 | [Test infrastructure](002-test-infrastructure.md) |
| 003 | `specified` | 001, 002 | [CTAPHID transport](003-ctaphid-transport.md) |
| 004 | `specified` | 001, 002, 003 | [Flash KV, user presence, and crypto HAL](004-flash-kv-up-crypto.md) |
| 005 | `specified` | 001, 002, 003, 004 | [CTAP2 core credentials](005-ctap2-core.md) |
| 006 | `specified` | 001, 002, 003, 004, 005 | [ClientPIN, resident keys, and Reset](006-clientpin-rk-reset.md) |
| 007 | `specified` | 001, 002, 003, 004, 005, 006 | [Documentation](007-documentation.md) |
