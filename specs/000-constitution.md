# 000 — Constitution

- Status: `specified`
- Depends on: none

## Goal

Lock the architectural rules, C/C++ and Pico SDK conventions, USB HID and CTAP vocabulary, memory and flash invariants, cryptographic stack boundaries, and project layout so implementations do not drift across specifications.

## Language

Code, comments, commit messages, documentation, and technical files are English. Files named `*-PT.md` are Brazilian Portuguese.

## Workspace

The repository is a single-component Pico SDK firmware project using the skeleton-cpp-style layout: a root orchestrator `Makefile` delegating to `fdrp2040/Makefile`, shell automation under `.make/`, firmware sources under `fdrp2040/src/`, and host Catch2 tests under `fdrp2040/tests/`. The build is CMake-primary through the Pico SDK; the Makefile and `.make/` scripts are a thin developer facade over `cmake --build`. Third-party dependencies are project-local, git-ignored checkouts under `third_party/`, populated by `make setup`; no third-party source is committed.

**Project configuration overrides (effective `.skeleton.yaml` contract):** `install: false`, `package: false`, `install_system: false`, `windows: false`. The project has no `install`, `uninstall`, `install-system`, `uninstall-system`, `package`, `deb`, or `build-windows` targets, no binary installer, no Debian packaging, no `dist/` directory, and no udev rule file; Linux udev setup is documentation-only. Because this is a CMake/Pico SDK firmware rather than a desktop CLI, build outputs stay in git-ignored `build/` and `bin/` (no `target/` tree), and `make build` configures `Release` by default.

| Directory / File | Role |
| --- | --- |
| `Makefile` | Root orchestrator delegating to `$(MAKE) -C fdrp2040` |
| `fdrp2040/Makefile` | Component targets delegating to `../.make/*.sh`; self-documenting `help` |
| `.make/` | Bash helper scripts: `setup.sh`, `pico_sdk.sh`, `build.sh`, `test.sh`, `check.sh`, `lint.sh`, `fmt.sh`, `quality.sh`, `run.sh`, `flash.sh`, `clean.sh` |
| `CMakeLists.txt` | Pico SDK firmware target `fdrp2040` (UF2/ELF); sources under `fdrp2040/src/` |
| `pico_sdk_import.cmake` | Local Pico SDK import script copied by `make setup` (git-ignored) |
| `.gitignore` | Bannered ignore rules for secrets, CPP/build/Pico artifacts, editors, and OS noise; no `dist/`, no AI tooling entries |
| `fdrp2040/src/main.c` | Firmware entry: boot tests/provisioning, USB HID TX queue, CTAPHID wiring, main service loop |
| `fdrp2040/src/usb/tusb_config.h` | TinyUSB device configuration (HID-only in production; no CDC/MSC) |
| `fdrp2040/src/usb/tusb_config_check.c` | Compile-time assertions that enforce HID-only device configuration |
| `fdrp2040/src/usb/usb_descriptors.c` / `.h` | USB device/configuration/HID report descriptors, string descriptors, HID callbacks, VID/PID macros |
| `fdrp2040/src/ctaphid/ctaphid.h` | CTAPHID constants, packet view type, parse/build/fragment declarations, callback API |
| `fdrp2040/src/ctaphid/ctaphid_frame.c` | INIT/CONT packet parse/build and response fragmentation helpers |
| `fdrp2040/src/ctaphid/ctaphid.c` | CTAPHID channel table (8 slots with LRU recycling), reassembly, command dispatch, keep-alive timer |
| `fdrp2040/src/flash/crc32.c` / `crc32.h` | IEEE CRC-32 (ISO-HDLC/Ethernet) helper |
| `fdrp2040/src/flash/flash_kv.c` / `flash_kv.h` | Persistent key-value store in the last 64 KiB of SPI flash (superblock + append log + compaction) |
| `fdrp2040/src/board/user_presence.c` / `user_presence.h` | BOOTSEL/GPIO presence debounce, LED presence/wink feedback, millis helper |
| `fdrp2040/src/crypto/crypto_hal.c` / `crypto_hal.h` | SHA-256, HMAC-SHA256, AES-256-CBC, ECDSA/ECDH P-256, keypair, CSPRNG |
| `fdrp2040/src/crypto/mbedtls_config.h` | Firmware MbedTLS configuration: SHA-256/SHA-224/MD/AES-CBC only, no TLS/heap paths |
| `fdrp2040/src/crypto/mbedtls_config_host.h` | Minimal MbedTLS configuration for host Catch2 vectors |
| `fdrp2040/src/ctap2/cbor_helpers.c` / `.h` | Fixed-buffer QCBOR encode/decode helper API |
| `fdrp2040/src/ctap2/provision.c` / `.h` | First-boot generation/loading of `master_key`, `aaguid`, and global `sign_count` |
| `fdrp2040/src/ctap2/ctap2.c` / `ctap2.h` | CTAP2 status/command constants, dispatch, `authenticatorGetInfo` |
| `fdrp2040/src/ctap2/ctap2_make_credential.c` / `.h` | `authenticatorMakeCredential` (non-resident and resident) |
| `fdrp2040/src/ctap2/ctap2_get_assertion.c` / `.h` | `authenticatorGetAssertion` and `authenticatorGetNextAssertion` |
| `fdrp2040/src/ctap2/clientpin.c` / `.h` | `authenticatorClientPIN` protocol 1, retries, PIN token, `pinUvAuthParam` verification |
| `fdrp2040/src/ctap2/ctap2_reset.c` / `.h` | `authenticatorReset` boot window, presence, wipe, and regeneration |
| `fdrp2040/src/cred/credential.c` / `credential.h` | Non-resident 97-byte credential ID and deterministic P-256 key derivation |
| `fdrp2040/src/cred/resident.c` / `resident.h` | Resident credential slot storage (`rk_0`..`rk_7`), encrypted private seeds, per-slot counters |
| `fdrp2040/tests/` | Host Catch2 suite (`*.cpp`), `test_main.cpp`, and host fakes `flash_kv_fake.c` / `user_presence_fake.c`; binary `bin/fdrp2040-tests` |
| `fdrp2040/lib/` | Local Catch2 `catch.hpp` `v2.13.10` downloaded by `make setup` (git-ignored) |
| `third_party/README.md` | Tracked documentation of ignored local dependency directories and pinned sources |
| `third_party/qcbor/` | Local QCBOR `v1.7.1` checkout (git-ignored; static buffers; no heap) |
| `third_party/micro-ecc/` | Local micro-ecc commit `13d27b5c093ff99246b87bad0b4e496afcd5fa41` checkout (git-ignored; `uECC_secp256r1`) |
| `third_party/pico-sdk/` | Local Pico SDK `2.1.1` checkout with TinyUSB/MbedTLS submodules (git-ignored) |
| `build/` | CMake out-of-tree build directory (git-ignored) |
| `bin/` | UF2/ELF copies, local flash helper, host test binary and host objects (git-ignored; `bin/.gitkeep` tracked) |
| `demos/` | Hardware check notes and scripts: `usb_enum.md`, `ctaphid_ping.sh`, `milestone2_check.md`, `milestone3_ctap2.md`, `conformance.md` |
| `docs/` | Bilingual public guides: `architecture`, `building`, `ctap-support`, `security-notes`, and `user-guide`, each with an English file and a `*-PT.md` counterpart |
| `specs/` | Architectural specifications governing the project |
| `LICENSE` | MIT license text (`Copyright (c) 2026 fdrp2040 contributors`) required from the first commit |
| `README.md` | English overview (bootstrap stub from first commit; full depth in `008`) |
| `README-PT.md` | Brazilian Portuguese overview (bootstrap stub with README; full depth in `008`) |

## Target environment & C/C++ standards

- **Toolchain**: Arm GNU Toolchain for Cortex-M0+ (`arm-none-eabi-gcc`, newlib, `libstdc++-arm-none-eabi-newlib`) via Pico SDK; CMake 3.13+; C11 for firmware modules, C++20 for host Catch2 tests.
- **SDK / board**: Raspberry Pi Pico SDK (CMake) with MbedTLS and TinyUSB submodules; default board `pico` (RP2040), dual-core Cortex-M0+, no FPU, no Secure Element / OTP.
- **Project configuration**: `install: false`, `package: false`, `install_system: false`, `windows: false`; CMake-primary build output in `build/` and `bin/`; no `target/` tree, no installer or package targets.
- **External dependencies (allowed)**:
  - Pico SDK (includes TinyUSB device stack, MbedTLS integration, Pico stdlib/unique ID/rand/flash libraries).
  - TinyUSB in device mode with **HID only** in production; `CFG_TUD_HID = 1`, `CFG_TUD_CDC = 0`, `CFG_TUD_MSC = 0`, 64-byte endpoint buffer.
  - QCBOR `v1.7.1` under `third_party/qcbor/` for deterministic CBOR (RFC 8949) with caller-owned fixed buffers and no heap.
  - micro-ecc under `third_party/micro-ecc/` configured with only `uECC_secp256r1` enabled (`uECC_OPTIMIZATION_LEVEL=2`, `uECC_SUPPORT_COMPRESSED_POINT=0`, other curves disabled).
  - MbedTLS from the Pico SDK used **exclusively** for SHA-256/SHA-224, HMAC-SHA256, and AES-256-CBC; no TLS, X.509, entropy platform, or heap-allocating APIs.
- **Formatting & quality**:
  - `make quality` runs `.make/fmt.sh` (clang-format when installed), `.make/lint.sh` (cppcheck when installed, fails on findings), `.make/test.sh` (host Catch2 suite), and `.make/build.sh` (Release firmware); each step fails fast.
  - `make check` runs host syntax passes (`-fsyntax-only`) over portable firmware sources.
  - No dynamic allocation (`malloc`, `calloc`, `realloc`, `free`, C++ `new`/`delete`) in firmware `src/` production code; host tests may use host libc.
- **Architecture & entry point**:
  - Protocol layers call downward only: USB → CTAPHID → CTAP2 → credential, crypto, flash, and board helpers.
  - `fdrp2040/src/main.c` initializes subsystems and runs the TinyUSB + CTAPHID service loop; protocol and cryptographic algorithms stay in their modules.
  - Flash program/erase helpers are `__not_in_flash_func` and wrap `flash_range_erase`/`flash_range_program` with `save_and_disable_interrupts`/`restore_interrupts`; never execute from XIP while programming the same flash.
  - `pico_enable_stdio_usb` and `pico_enable_stdio_uart` are disabled for the firmware target.

## Memory model & flash layout

1. **Zero heap**: USB packet buffers, CTAPHID tune/response buffers, CBOR scratch, credential blobs, PIN state, and channel contexts are static or fixed-size stack arrays.
2. **USB HID report size**: 64 bytes IN and 64 bytes OUT; no report IDs in the descriptor.
3. **CTAPHID limits**: INIT packet payload capacity 57 bytes; CONT packet payload capacity 59 bytes; maximum reassembled message `CTAPHID_MAX_MESSAGE = 1200` bytes; channel table has exactly **8** slots with LRU recycling.
4. **Flash persistence region**: last **64 KiB** of SPI flash at `PICO_FLASH_SIZE_BYTES - 0x10000` (`FLASH_KV_REGION_SIZE = 0x10000`). Page size is 256 bytes; first page stores the superblock (`magic 'FSS1'`, version 1, generation, CRC32); remaining pages hold an append-only record log with 4-byte-aligned records (magic `'FRE1'`, flags live `0x01`/tombstone `0x02`, key length max 16, value length max 256, payload CRC32). Scanning skips erased `0xff` padding between pages and continues past a corrupted record so a newer valid/live record wins; tombstone deletes keys; compaction rewrites live records (up to 32 entries) under the XIP-safe discipline.
5. **Durable keys**: `master_key` (32 bytes), `aaguid` (16 bytes), `sign_count` (4-byte little-endian global non-resident assertion counter), `pin_hash` (16 bytes), `pin_retries` (1 byte), and resident slots `rk_0`..`rk_7` (247-byte records); `selftest` is a temporary boot-test key deleted after the check.
6. **Wear policy**: non-resident credentials are derived deterministically from the flash-stored master key so routine registrations do not write flash; resident credentials use the fixed slot table in `flash_kv`, which appends records and compacts only when space runs out.
7. **Entropy**: firmware CSPRNG draws from `pico/rand.h` (`get_rand_32`) through `crypto_hal`; host builds read `/dev/urandom`.

## USB device identity

| Field | Value / rule |
| --- | --- |
| Product string | Exact: `fdrp2040 FIDO2 Key` |
| Manufacturer string | Exact: `fdrp2040` |
| Serial number string | Board-unique ASCII hex produced by `pico_get_unique_board_id_string` into a static buffer |
| Vendor ID / Product ID | CMake cache variables `FDRP2040_USB_VID` / `FDRP2040_USB_PID`; defaults `0x1209` / `0x0001` (pid.codes-compatible) |
| USB device version | `bcdDevice = 0x0100`; device class/subclass/protocol `0x00`; EP0 size 64 |
| Configuration | One HID interface (`HID_ITF_PROTOCOL_NONE`), endpoint OUT `0x01`, IN `0x81`, packet size 64, polling interval 5 ms, power 100 mA, attribute `0x00` |
| HID Usage Page | `0xF1D0` (FIDO Alliance) |
| HID Usage | `0x01` (U2F Authenticator Device) |
| Report descriptor | Input report usage `0x20` and output report usage `0x21`, each 8-bit fields × 64, data/var/abs, no report IDs |

## CTAPHID command vocabulary

| Command | Code | Spec owner | Behavior summary |
| --- | --- | --- | --- |
| `CTAPHID_PING` | `0x01` | `003` | Echo payload across INIT/CONT frames |
| `CTAPHID_MSG` | `0x03` | `003` | U2F/CTAP1 not implemented; returns ISO7816 `0x6D00` |
| `CTAPHID_INIT` | `0x06` | `003` | Broadcast-only CID allocation and version/capability response |
| `CTAPHID_WINK` | `0x08` | `003`, `004` | Invoke LED wink callback; empty success response |
| `CTAPHID_CBOR` | `0x10` | `003`, `005`..`007` | Reassemble and dispatch CTAP2 CBOR command |
| `CTAPHID_CANCEL` | `0x11` | `003` | Empty success response when idle |
| `CTAPHID_KEEPALIVE` | `0x3B` | `003` | Device-sent every 100 ms while armed; status `0x01` processing or `0x02` UP needed |
| `CTAPHID_ERROR` | `0x3F` | `003` | Error response command (`0xBF` on wire) with 1-byte error code |

Broadcast CID `0xFFFFFFFF` is reserved for INIT and never allocated. INIT reports protocol version `2`, device version `1.0.0`, capabilities `0x05` (`WINK | CBOR`), and an 8-byte nonce echo plus 4-byte CID in a 17-byte payload. Error codes: `INVALID_CMD 0x01`, `INVALID_PAR 0x02`, `INVALID_LEN 0x03`, `INVALID_SEQ 0x04`, `MSG_TIMEOUT 0x05`, `CHANNEL_BUSY 0x06`, `LOCK_REQUIRED 0x0A`, `INVALID_CHANNEL 0x0B`, `OTHER 0x7F`. `CTAPHID_MAX_CHANNELS = 8`; when the table is full, INIT recycles the least-recently-used idle channel that is not assembling, not the shared RX owner, and not the armed keep-alive channel; otherwise it returns `CHANNEL_BUSY`.

## CTAP2 authenticator command vocabulary

| Command | Code | Spec owner | Behavior summary |
| --- | --- | --- | --- |
| `authenticatorMakeCredential` | `0x01` | `005`, `006`, `007` | ES256 (`-7`) packed self-attestation; non-resident default; `rk=true` creates resident slot; UP and PIN enforcement |
| `authenticatorGetAssertion` | `0x02` | `005`, `006`, `007` | allowList (resident or non-resident) or resident lookup by `rpId`; UP, PIN auth, counters, signatures |
| `authenticatorGetInfo` | `0x04` | `005` | Versions `FIDO_2_0`; 16-byte AAGUID; options `rk:true`, `up:true`, `clientPin:<state>`; `maxMsgSize:1200`; `pinUvAuthProtocols:[1]` |
| `authenticatorClientPIN` | `0x06` | `006` | Protocol 1 only: ECDH P-256 + `SHA-256(Z)`; subcommands `getRetries`, `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken` |
| `authenticatorReset` | `0x07` | `007` | Requires `up_millis_since_boot() <= 10000` and presence; formats flash KV, regenerates master key/AAGUID, clears PIN/slots/sign counter |
| `authenticatorGetNextAssertion` | `0x08` | `007` | Continues resident enumeration after GetAssertion reports `numberOfCredentials > 1`; cleared by other commands or exhaustion |

Resident slot limit is 8 (`rk_0`..`rk_7`), record length 247 bytes; user id cap 32 bytes, user name and display name cap 16 bytes each; non-resident credential ID is 97 bytes; resident credential ID is 32 bytes. Signature counters are uint32; overflow guards reject further increments. ClientPIN protocol 1 only: PIN length 4..63 bytes, PIN hash `LEFT(SHA-256(PIN), 16)` stored in `pin_hash`, retries start at 8 and are clamped at 0 (`CTAP2_ERR_PIN_BLOCKED` until reset), token is 32 random bytes stored in RAM and invalidated by new `getPINToken`/`setPIN`/`changePIN`/reset. `pinUvAuthParam` is `LEFT(HMAC-SHA-256(pinUvAuthToken, signedMessage), 16)` with protocol `1`; absent fields return `CTAP2_ERR_PIN_REQUIRED` (`0x36`), bad protocol/token/HMAC return `CTAP2_ERR_PIN_AUTH_INVALID` (`0x33`), blocked retries return `CTAP2_ERR_PIN_BLOCKED` (`0x32`), and verified PIN sets UV flag `0x04` in authenticator data.

### CTAP2 status byte

Every CBOR response begins with a 1-byte status. Success is `CTAP2_OK = 0x00`; error-only responses have length 1. Codes used: `CTAP1_ERR_INVALID_COMMAND 0x01`, `CTAP2_ERR_INVALID_CBOR 0x12`, `CTAP2_ERR_MISSING_PARAMETER 0x14`, `CTAP2_ERR_UNSUPPORTED_ALGORITHM 0x26`, `CTAP2_ERR_OPERATION_DENIED 0x27`, `CTAP2_ERR_KEY_STORE_FULL 0x28`, `CTAP2_ERR_UNSUPPORTED_OPTION 0x2B`, `CTAP2_ERR_NO_CREDENTIALS 0x2E`, `CTAP2_ERR_USER_ACTION_TIMEOUT 0x2F`, `CTAP2_ERR_NOT_ALLOWED 0x30`, `CTAP2_ERR_PIN_INVALID 0x31`, `CTAP2_ERR_PIN_BLOCKED 0x32`, `CTAP2_ERR_PIN_AUTH_INVALID 0x33`, `CTAP2_ERR_PIN_REQUIRED 0x36`.

## Cryptographic algorithms

| Algorithm | Library | Use |
| --- | --- | --- |
| SHA-256 | MbedTLS | Digests, CTAP hashing, ClientPIN protocol 1 KDF `SHA-256(Z)`, PIN hash |
| HMAC-SHA256 | MbedTLS | Non-resident key derivation, resident wrap key, ClientPIN protocol 1 `pinUvAuthParam` |
| AES-256-CBC | MbedTLS | ClientPIN protocol 1 encryption/decryption, resident private-seed encryption (zero IV for ClientPIN, per-slot random IV for residents) |
| ECDSA P-256 | micro-ecc `uECC_secp256r1` | Credential signing, packed self-attestation |
| ECDH P-256 | micro-ecc `uECC_secp256r1` | ClientPIN key agreement |
| Random bytes | `pico/rand.h` / ROSC on firmware, `/dev/urandom` on host | Nonces, keys, AAGUID, tokens, resident IDs/IVs |

## User presence

- Default presence source: BOOTSEL via QSPI CS using SRAM-resident helpers (`__no_inline_not_in_flash_func`), **or** active-low GPIO selected by CMake/compile definition `FDRP2040_UP_GPIO` when non-negative.
- Debounce is 20 ms of stable samples; `up_wait_for_present` blinks the onboard LED every 250 ms while waiting and uses 60 s CTAP2 timeouts; `up_wink` defaults to 200 ms and toggles LED in 40 ms on/off steps.
- `up_init` configures the onboard LED output low; LED fail pattern is 500 ms on/off forever; boot self-test pass is a 100 ms on/off double blink.

## Specs are the definition

Behavior is whatever the spec text says. A spec does not point at an external repository or non-existent tools as the source of truth for interfaces. All interfaces, module boundaries, error messages, buffer sizes, and protocol behaviors live within these files. Normative CTAP/FIDO names are used as vocabulary; concrete wire behavior required of **fdrp2040** is restated in the numbered specs.

## Tests & validation

1. **Host unit tests** (`fdrp2040/tests/`, run by `make test`): 28 Catch2 cases across framing, CBOR helpers, provisioning, credential derivation, crypto vectors, ClientPIN protocol 1, resident slots/enumeration, and reset; host-only fakes emulate flash KV and user presence without RP2040 silicon.
2. **Firmware build gate**: `make build` produces `build/fdrp2040.uf2` and `build/fdrp2040.elf`, copies them to `bin/`, and emits the local flash helper `bin/fdrp2040`.
3. **Quality gate**: `make quality` runs fmt → lint → test → build and is the gate for every change; it requires neither USB hardware nor `fido2-token`.
4. **Hardware / conformance demos** (`demos/`): enumeration in `001`; `demos/ctaphid_ping.sh` in `003`; boot self-test and WINK in `004`; `fido2-token -I` then `fido2-cred`/`fido2-assert` in `005`; PIN, resident Passkeys, Reset, and full libfido2 conformance in `006`/`007`.
5. **Early verification ladder**: each numbered feature spec keeps a human-runnable checkpoint that works with only earlier capabilities; later commands are not required by earlier checkpoints.

## Work order

Specs follow numerical order: `000` through `008`. Specs begin as `draft` or `specified`; exactly one spec is `implementing` at a time; tasks are checked off one by one with passing tests before marking a spec `done`.

- Implement code and tests for feature specs before public documentation specs.
- Root `README*` stubs and `LICENSE` are required in the earliest foundation tasks; full bilingual README depth and `docs/` guides run last (`008`).
- `spec-implement-all` drains non-documentation work across the suite before documentation tasks.
- Delivered capability mapping: Milestone 1 → `003`; Milestone 2 → `004`; Milestone 3 → `005`; Milestone 4 → `006` + `007`; public docs → `008`.

## Out of scope

This spec does not implement executable code or build outputs.

## Tasks

None. This constitution is inherited by all subsequent specifications.
