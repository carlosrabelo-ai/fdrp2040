# 000 — Constitution

- Status: `done`
- Depends on: none

## Goal

Lock the architectural rules, C/C++ and Pico SDK conventions, USB HID and CTAP vocabulary, memory and flash invariants, cryptographic stack boundaries, and project layout so implementations do not drift across specifications.

## Language

Code, comments, commit messages, documentation, and technical files are English. Files named `*-PT.md` are Brazilian Portuguese.

## Workspace

The repository is a single-component Pico SDK firmware project with a **skeleton-cpp-style** layout: root orchestrator `Makefile` + `.make/` scripts, and all firmware sources under the `fdrp2040/` component directory. Firmware build remains Pico SDK CMake (thin Make facade). Host Catch2 tests live under `fdrp2040/tests/`. Third-party dependencies are project-local, git-ignored checkouts under `third_party/` populated by `make setup`; no third-party source is committed.

| Directory / File | Role |
| --- | --- |
| `Makefile` | Root orchestrator (`$(MAKE) -C fdrp2040`) |
| `fdrp2040/Makefile` | Component targets delegating to `../.make/*.sh` |
| `.make/` | Bash helper scripts (`build.sh`, `test.sh`, `quality.sh`, `package.sh`, …) |
| `CMakeLists.txt` | Pico SDK firmware target `fdrp2040` (UF2/ELF); sources under `fdrp2040/src/` |
| `fdrp2040/src/main.c` | Firmware entry: init USB, CTAPHID, flash, crypto; main loop |
| `fdrp2040/src/usb/tusb_config.h` | TinyUSB device configuration (HID-only in production) |
| `fdrp2040/src/usb/usb_descriptors.c` | USB device/configuration/HID report descriptors and string callbacks |
| `fdrp2040/src/usb/usb_descriptors.h` | Public USB descriptor helpers and VID/PID macros |
| `fdrp2040/src/ctaphid/ctaphid.c` / `ctaphid.h` | CTAPHID framing, channel state machine, keep-alive |
| `fdrp2040/src/ctap2/ctap2.c` / `ctap2.h` | CTAP2 command dispatch and authenticator methods |
| `fdrp2040/src/ctap2/ctap2_reset.c` / `ctap2_reset.h` | `authenticatorReset` window, presence, and wipe |
| `fdrp2040/src/ctap2/cbor_helpers.c` / `cbor_helpers.h` | QCBOR encode/decode helpers with fixed buffers |
| `fdrp2040/src/flash/flash_kv.c` / `flash_kv.h` | Persistent key-value store in the last 64 KiB of SPI flash |
| `fdrp2040/src/board/user_presence.c` / `user_presence.h` | BOOTSEL / GPIO presence with debounce and LED feedback |
| `fdrp2040/src/crypto/crypto_hal.c` / `crypto_hal.h` | SHA-256, HMAC-SHA256, AES-256-CBC, ECDSA/ECDH P-256, CSPRNG |
| `fdrp2040/src/cred/credential.c` / `credential.h` | Non-resident credential derivation |
| `fdrp2040/src/cred/resident.c` / `resident.h` | Resident credential slot storage (`rk_N`) |
| `fdrp2040/tests/` | Host Catch2 tests (`bin/fdrp2040-tests`) |
| `fdrp2040/lib/` | Local host test dependency cache (Catch2 `catch.hpp` downloaded by `make setup`; git-ignored) |
| `third_party/qcbor/` | Local QCBOR 1.7.1 checkout fetched by `make setup` (git-ignored; static buffers; no heap) |
| `third_party/micro-ecc/` | Local micro-ecc checkout fetched by `make setup` (git-ignored; `uECC_secp256r1`, ARMv6-M) |
| `third_party/pico-sdk/` | Local Pico SDK 2.1.1 checkout fetched by `make setup` (git-ignored; MbedTLS/TinyUSB submodules) |
| `demos/` | Optional host scripts exercising `fido2-token` / `fido2-assert` / `fido2-cred` against hardware |
| `build/` | CMake out-of-tree build directory (git-ignored) |
| `bin/` | UF2/ELF copies, flash helper, and host test binary (git-ignored; `bin/.gitkeep` tracked) |
| `dist/` | Debian package output (git-ignored) |
| `specs/` | Architectural specifications governing the project |
| `LICENSE` | Project license (required from the first commit / foundation) |
| `README.md` | English overview (stub required from first commit; full depth in `007`) |
| `README-PT.md` | Brazilian Portuguese overview (stub with README; full depth in `007`) |
| `docs/` | Public guides (created/filled by `007`, not by foundation) |
| `.gitignore` | Ignores `build/`, `bin/*`, `dist/`, `third_party/` local checkouts, `pico_sdk_import.cmake`, Catch2 header, editor/OS noise |

## Target environment & C/C++ standards

- **Toolchain**: Arm GNU Toolchain for Cortex-M0+ via Pico SDK (C11 and C++17 allowed in firmware; prefer C for protocol modules). Host unit tests compile with a desktop GCC/Clang (C11).
- **SDK**: Raspberry Pi Pico SDK (CMake). Target board default: `pico` (RP2040). Dual-core Cortex-M0+, no FPU, no Secure Element / OTP.
- **External dependencies (allowed)**:
  - Pico SDK (includes TinyUSB device stack and MbedTLS integration).
  - TinyUSB in **device mode**, **HID class only** in production builds — CDC and MSC must not be enabled in the production `tusb_config.h`.
  - QCBOR (local git-ignored checkout under `third_party/qcbor/`, fetched by `make setup`) for deterministic/canonical CBOR (RFC 8949) as required by CTAP2.
  - micro-ecc (local git-ignored checkout under `third_party/micro-ecc/`, fetched by `make setup`) configured for `uECC_secp256r1` optimized for ARMv6-M / Cortex-M0+.
  - MbedTLS (from Pico SDK) **exclusively** for SHA-256, HMAC-SHA256, and AES-256-CBC. Do not use MbedTLS heap APIs or TLS protocol features.
- **Formatting & quality**:
  - Firmware and host tests must build with warnings treated as errors where the harness enables `-Werror` (or equivalent).
  - `make quality` runs formatting pass (if configured), lint, host tests, and a release firmware build.
  - No dynamic allocation in firmware paths: `malloc`, `calloc`, `realloc`, `free`, and C++ `new`/`delete` are forbidden in `src/` production code.
- **Architecture & entry point**:
  - `src/main.c` initializes subsystems and runs the TinyUSB + CTAPHID service loop; it does not embed CBOR or crypto algorithms inline.
  - Protocol layers call downward only: USB → CTAPHID → CTAP2 → crypto/flash/board.
  - Flash program/erase routines that touch XIP-backed flash must be marked `__not_in_flash_func`, disable interrupts (`save_and_disable_interrupts` / restore), and never execute from XIP while programming the same flash.

## Memory model & flash layout

1. **Zero heap**: all USB packet buffers, CBOR encode/decode scratch, credential blobs, PIN state, and channel contexts are static (BSS/data) or automatic stack arrays with compile-time sizes.
2. **USB HID report size**: 64 bytes IN and 64 bytes OUT.
3. **CTAPHID payload sizes**: INIT packet application payload capacity is 57 bytes; CONT packet application payload capacity is 59 bytes.
4. **Maximum CTAP message size**: `maxMsgSize` advertised and enforced as **1200** bytes (static receive/transmit assembly buffers ≥ 1200 bytes).
5. **Flash persistence region**: the last **64 KiB** of the SPI flash image:
   - Base offset: `PICO_FLASH_SIZE_BYTES - 0x10000`.
   - All durable authenticator state (master key, AAGUID, PIN hash/retries, resident credential slots, monotonic counters metadata) lives in this region via `flash_kv`.
6. **Wear policy**: non-resident credentials are derived deterministically with HMAC-SHA256 from a flash-stored master key so routine registrations do not rewrite flash; resident keys use a fixed slot table with basic wear-leveling in `flash_kv`.
7. **Entropy**: CSPRNG seeding draws from hardware entropy (`pico/rand.h` / ROSC) through `crypto_hal`.

## USB device identity

| Field | Value / rule |
| --- | --- |
| Product string | Exact: `fdrp2040 FIDO2 Key` |
| Serial number string | Derived from the board unique ID via `pico_get_unique_board_id_string` (null-terminated ASCII hex as provided by the SDK helper) |
| Vendor ID / Product ID | CMake-configurable; **development default** `0x1209` / `0x0001` (pid.codes-compatible) |
| HID Usage Page | `0xF1D0` (FIDO Alliance) |
| HID Usage | `0x01` (U2F Authenticator Device) |
| Report size | 8-bit fields, report count 64 (IN and OUT) |

## CTAPHID command vocabulary

| Command | Code | Spec owner | Notes |
| --- | --- | --- | --- |
| `CTAPHID_PING` | `0x01` | `003` | Echo payload |
| `CTAPHID_MSG` | `0x03` | `005` | U2F/CTAP1 is not implemented; returns ISO7816 `0x6D00` |
| `CTAPHID_INIT` | `0x06` | `003` | Allocate/return channel ID |
| `CTAPHID_WINK` | `0x08` | `003` | Visual feedback via LED |
| `CTAPHID_CBOR` | `0x10` | `005`, `006` | CTAP2 CBOR commands |
| `CTAPHID_CANCEL` | `0x11` | `003` | Cancel outstanding operation |
| `CTAPHID_KEEPALIVE` | `0x3B` | `003` | Sent every **100 ms** during crypto or user-presence wait |

Channel IDs (`CID`) support concurrent INIT/CONT reassembly per the CTAPHID state machine defined in `003`. Broadcast CID `0xFFFFFFFF` is used for `CTAPHID_INIT` as specified by CTAPHID.

## CTAP2 authenticator command vocabulary

| Command | Code | Spec owner | Required behavior summary |
| --- | --- | --- | --- |
| `authenticatorMakeCredential` | `0x01` | `005` (non-resident), `006` (resident) | Packed self-attestation; UP; options |
| `authenticatorGetAssertion` | `0x02` | `005`, `006` | `rpIdHash`, allowList, `signCount`, UP |
| `authenticatorGetInfo` | `0x04` | `005` | Versions `FIDO_2_0`; AAGUID; options `rk`, `up`, `clientPin`; `maxMsgSize` 1200; `pinUvAuthProtocols` `[1]` |
| `authenticatorClientPIN` | `0x06` | `006` | Protocol 1: ECDH P-256 + `SHA-256(Z)` + AES-256-CBC; `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken`; `pinRetries` with lock after **8** failures |
| `authenticatorReset` | `0x07` | `006` | Secure wipe of flash KV region; regenerate master key and AAGUID; requires physical presence within **10 seconds** after boot |
| `authenticatorGetNextAssertion` | `0x08` | `006` | Continue resident-credential enumeration after GetAssertion returns `numberOfCredentials` > 1 |

## Cryptographic algorithms

| Algorithm | Library | Use |
| --- | --- | --- |
| SHA-256 | MbedTLS | Digests, CTAP hashing |
| HMAC-SHA256 | MbedTLS | Non-resident key derivation, ClientPIN protocol 1 `pinUvAuthParam` |
| AES-256-CBC | MbedTLS | ClientPIN protocol 1 encryption |
| ECDSA P-256 | micro-ecc `uECC_secp256r1` | Credential signing, attestation |
| ECDH P-256 | micro-ecc `uECC_secp256r1` | ClientPIN key agreement |
| Random bytes | `pico/rand.h` / ROSC via `crypto_hal` | Nonces, keys, AAGUID, master key |

## User presence

- Default presence source: BOOTSEL button read via QSPI CS using `hardware/structs/ioqspi.h` routines that execute from SRAM (not XIP), **or** a CMake-configurable GPIO.
- Debounce is mandatory.
- Onboard LED provides wink / presence feedback.

## Specs are the definition

Behavior is whatever the spec text says. A spec does not point to an external repository or non-existent tools as the source of truth for interfaces. All interfaces, module boundaries, error messages, buffer sizes, and protocol behaviors live within these files. Normative CTAP/FIDO names are used as vocabulary; concrete wire behavior required of **fdrp2040** is restated in the numbered specs.

## Tests & validation

1. **Host unit tests** (`fdrp2040/tests/`, run by `make test`): framing, CBOR helpers, credential derivation math, and other logic that does not require RP2040 silicon.
2. **Firmware build gate**: `make build` produces `fdrp2040.uf2` and `fdrp2040.elf` without warnings-as-errors failures.
3. **Hardware / conformance demos** (`demos/` and manual steps in Acceptance): flash + enumerate as early as `001`; CTAPHID INIT/PING in `003`; wink/self-test in `004`; `fido2-token -I` only after GetInfo in `005`; `fido2-cred` / `fido2-assert` and PIN/reset in `005`/`006`. CI without hardware still requires host tests + firmware build under `make quality`.
4. **Early verification ladder**: each numbered feature spec must keep a human-runnable checkpoint that works with only the capabilities implemented so far (see [INDEX.md](INDEX.md)). Do not require a later CTAP2 command to validate an earlier transport milestone (for example, do not require `fido2-token -I` to pass Milestone 1).

## Work order

Specs follow numerical order: `000` through `007`. When extending or implementing:

- Specs begin as `draft` or `specified`.
- Exactly one spec is `implementing` at a time.
- Tasks are checked off one by one, with passing tests before marking the spec `done`.
- Implement code and tests for feature specs before public documentation specs. Root `README*` stub and `LICENSE` are required in the first commit / earliest foundation tasks; full bilingual README depth and `docs/` tasks run last (`007`).
- **spec-implement-all** drains non-documentation work across suites before documentation tasks.
- Delivery milestones map as: Milestone 1 → `003`; Milestone 2 → `004`; Milestone 3 → `005`; Milestone 4 → `006`.

## Out of scope

This spec does not implement executable code or package files.

## Tasks

None. This constitution is inherited by all subsequent specifications.
