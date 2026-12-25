# 008 — Documentation

- Status: `specified`
- Depends on: `001`, `002`, `003`, `004`, `005`, `006`, `007`
- Kind: documentation

## Goal

A new contributor can learn what fdrp2040 is, build and flash it from the checkout, configure udev manually, exercise it over WebAuthn/libfido2, understand backup-key limits and disclaimers, and navigate the full bilingual README and `docs/` guide set without changing firmware behavior.

## Invariants

From [000-constitution.md](000-constitution.md):

- English technical docs; `README-PT.md` and every `docs/*-PT.md` are Brazilian Portuguese counterparts with matching section structure and meaning.
- Bootstrap README stubs from `001` already exist; this spec expands them to full product documentation and fills `docs/` (ten files total, five EN/PT pairs).
- Documentation specs may use file-existence, bilingual pairing, heading-parity, and relative-link acceptance.
- Specs remain the behavioral definition; docs must not contradict `000`–`007`; no firmware behavior change is required and `make quality` must remain green.
- The project has no system-wide binary installer, `.deb` package, or tracked udev rule; Linux udev configuration is documented manually only. `demos/` references must point to existing files.

## Behavior

### `README.md` (English, full depth)

Required structure and order:

1. `# fdrp2040` + one-paragraph description (FIDO2/CTAP2 authenticator firmware for Raspberry Pi RP2040).
2. `## Highlights` — plain bullets covering FIDO2/CTAP2, RP2040 USB HID, zero-heap firmware, CTAPHID, ClientPIN protocol 1, resident Passkeys, and CMake/Make + host Catch2 tests (no Debian packaging claim).
3. `## Prerequisites` — Pico SDK (or `make setup`), Arm embedded toolchain, CMake 3.13+, optional libfido2 tools (`fido2-token`, `fido2-cred`, `fido2-assert`), `clang-format`, `cppcheck` (no `dpkg-deb`).
4. `## Installation` — `make setup`, `make build`, `make flash UF2_MOUNT=...`; explicit statement that no system-wide binary installer or `.deb` package is provided, build/flash/run from checkout; link to `docs/building.md` for udev setup; manual UF2 copy note pointing to `demos/usb_enum.md`.
5. `## Usage` — `fido2-token`/`fido2-cred`/`fido2-assert` workflow, links to `docs/architecture.md`, `docs/building.md`, `docs/ctap-support.md`, `docs/security-notes.md`, and `docs/user-guide.md`; reference to demos (`demos/ctaphid_ping.sh`, `demos/milestone3_ctap2.md`, `demos/conformance.md`).
6. `### Using as a backup key` under Usage — convenience/backup use for sites allowing multiple keys, not certified; bullets: no Secure Element/OTP (master key, PIN hash, resident keys in external SPI flash, readable/replaceable with physical access), no secure boot/trusted attestation (packed self-attestation proves nothing about model), lost/reset/damaged board loses resident Passkeys so keep another authenticator/recovery method, ClientPIN protocol 1 only / 8 resident slots / truncated metadata; reproducible personal/secondary use; pair with certified key for high-value accounts; link to `docs/security-notes.md`.
7. Risk notice ending the backup section: **Use at your own risk.** Project is provided "as is" without warranty or guarantee of security, reliability, or fitness for a particular purpose; do not use as sole authentication factor for valuable accounts.
8. `## Configuration` — `FDRP2040_USB_VID`, `FDRP2040_USB_PID`, `FDRP2040_UP_GPIO` (and CMake config pointer).
9. `## Project Layout` — top-level directories only (`CMakeLists.txt`, `bin/`, `demos/`, `docs/`, `specs/`, `third_party/`, etc.; no deep `src/` file dump, no `udev/` directory).
10. `## Development` — `make setup`, `make build`, `make flash`, `make test`, `make quality`, `make check`, `make clean`; no install/uninstall/package/deb targets; specs-driven workflow statement.
11. `## License` — link to the repository root `LICENSE` file and MIT statement.

### `README-PT.md`

Mirror `README.md` section-for-section in Brazilian Portuguese with exact heading translations: `# fdrp2040`, `## Destaques`, `## Pré-requisitos`, `## Instalação`, `## Uso`, `### Usando como chave de backup`, `## Configuração`, `## Estrutura do Projeto`, `## Desenvolvimento`, `## Licença`; carry the same technical values, links to PT docs (`docs/building-PT.md`, etc.), no installer/package claim, manual udev pointer, backup guidance, and **Use por sua conta e risco** disclaimer.

### `docs/` files

All ten files must exist, be non-empty, and be bilingual pairs with matching heading levels/order. English content requirements:

| File | Required content and headings |
| --- | --- |
| `docs/architecture.md` | `# Architecture`; `## Layers` (USB HID → CTAPHID → CTAP2 → credential/crypto/flash/board; micro-ecc + MbedTLS; downward-only calls); `## USB and CTAPHID` (VID/PID defaults, product string `fdrp2040 FIDO2 Key`, serial, single FIDO HID interface Usage Page `0xF1D0`/Usage `0x01`, 64-byte IN/OUT, CDC/MSC disabled, commands INIT/PING/WINK/CANCEL/KEEPALIVE/CBOR and `MSG` `0x6D00`, 8 channels/LRU, 100 ms keepalive, LED presence); `## CTAP2 commands` (MakeCredential, GetAssertion, GetInfo, ClientPIN, Reset, GetNextAssertion; packed attestation/ES256; allowList/resident; GetInfo fields; PIN protocol 1/KDF/pinUvAuthParam/UV flag; reset window; cursor cleared by other commands); `## Credentials` with `### Non-resident` (97-byte ID layout, HMAC key derivation with counter fallback, no flash write) and `### Resident (Passkeys)` (8 slots `rk_0`..`rk_7`, 247-byte record, `"rk-wrap"` AES-CBC, per-slot counters, metadata caps); `## Memory and flash map` (zero heap, static buffers, stack 2 KiB, 24×64 TX queue, 2×1200 CTAPHID buffers, flash region base/superblock/append log/compaction, durable keys); `## Out of scope` (no Secure Element/OTP, CDC/MSC, U2F/CTAP1, dynamic allocation/TLS/heap MbedTLS). |
| `docs/building.md` | `# Building`; `## Prerequisites`; `## Local dependencies (`make setup`)` with pinned table QCBOR `v1.7.1`, micro-ecc commit, Pico SDK `2.1.1`, Catch2 `v2.13.10`, `pico_sdk_import.cmake`, idempotence/env overrides; `## Build and flash` (`make setup/build/flash`, `build/` + `bin/` copies, local flash helper not installed, manual `cp`, enumeration checks `lsusb`/`fido2-token -L`/`-I` expectations); `## Make targets` table with only the ten current targets and statement no installer/`.deb`; `## udev rule` manual-only instructions: create `/etc/udev/rules.d/70-fdrp2040.rules` with `KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="0001", MODE="0660", GROUP="plugdev", TAG+="uaccess"`, reload with `udevadm control --reload-rules`, trigger `--subsystem-match=hidraw`, replug/restart browser, `plugdev` fallback, permission checks, rule directories `/run/udev/rules.d`/`/usr/lib/udev/rules.d` and `/etc` precedence; `## CMake configuration` table `FDRP2040_USB_VID`, `FDRP2040_USB_PID`, `FDRP2040_UP_GPIO`, `PICO_BOARD`, `CMAKE_BUILD_TYPE` plus override example; `## Host tests and quality` (`make test` portable modules + MbedTLS from SDK, Catch2 `bin/fdrp2040-tests`, `make quality` fmt/lint/test/build). |
| `docs/ctap-support.md` | `# CTAP support`; `## CTAPHID commands (`HID` 64-byte IN/OUT reports)` table all commands with codes/support/notes including `MSG` not implemented `0x6D00`, `KEEPALIVE` device-sent 100 ms statuses, 8-channel LRU, INIT caps `0x05` (WINK\|CBOR); `## CTAP2 commands` table MakeCredential/GetAssertion/GetInfo/ClientPIN/Reset/GetNextAssertion; `### authenticatorGetInfo response` table `versions: FIDO_2_0`, `aaguid` 16-byte flash, `options rk/up/clientPin`, `maxMsgSize 1200`, `pinUvAuthProtocols [1]`; `### ClientPIN subcommands (protocol 1)` table getRetries `0x01`, getKeyAgreement `0x02`, setPIN `0x03`, changePIN `0x04`, getPINToken `0x05`, KDF/formula, PIN 4..63, retries 8 lock at 0, token invalidation, pinUvAuthParam formula/error statuses; `## Credential limits` (97-byte nonresident ID, 32-byte resident ID, 8 slots, KEY_STORE_FULL, user caps 32/16/16, uint32 counters); `## authenticatorReset` (≤10 s boot window, presence, format/regenerate, NotAllowed); `## Error statuses used` table (`0x00`, `0x01`, `0x12`, `0x14`, `0x26`, `0x28`, `0x2E`, `0x2F`, `0x30`, `0x31`, `0x32`, `0x33`, `0x36`); `## Out of scope` (CTAP 2.1 credential management, large blobs, biometrics, config commands, PIN protocol 2, hmac-secret/extensions, U2F/CTAP1). |
| `docs/security-notes.md` | `# Security notes` opening with hobby/not certified + **Use at your own risk** as-is disclaimer; `## Hardware trust boundary` (no SE/OTP, external flash, physical debug/dump risk, no secure boot/cert chain/tamper resistance, USB identity); `## Attestation` (packed self-attestation by credential key, alg -7, no x5c, only ES256, others unsupported); `## User presence and reset` (BOOTSEL via SRAM QSPI CS or active-low GPIO, ≥20 ms debounce, LED wait/wink, reset ≤10 s + presence, what reset wipes, BOOTSEL-at-plug enters bootloader, presence limits); `## Flash persistence and wear` (64 KiB region, superblock/page 256/log/CRC/compaction, XIP-safe interrupts disabled, erased padding skip/corrupt rescan, deterministic nonresident registration, resident seed AES-CBC `"rk-wrap"`, PIN hash left SHA-256 no salt, boot self-test write/read/delete and LED patterns); `## PIN and cryptographic boundaries` (protocol 1 only, ephemeral P-256, `SHA-256(Z)`, AES-CBC zero IV, HMAC truncated 16, token RAM/invalidation, keypair per boot, retry clamp/reset, MbedTLS primitives only/no TLS/heap, QCBOR static buffers, micro-ecc P-256, CSPRNG ROSC, no dynamic allocation); `## Not implemented / known limits` (U2F/CTAP1 absent + `0x6D00`, no credential management/large blobs/biometric UV/config/extensions, 8 slots/user caps/counters, flash wear bounded by KV log, avoid unnecessary reset/registration loops). |
| `docs/user-guide.md` | `# User guide` opening with **Use at your own risk** as-is disclaimer; `## 1. Build and flash` (`make setup/build/flash`, enumeration `lsusb`, `fido2-token -L`, `fido2-token -I` expected `caps: 0x05`, `FIDO_2_0`, 16-byte AAGUID, options `rk`/`up`/`clientPin`, `maxMsgSize: 1200`, pin protocols 1); `## 2. Register and sign in on a website` (HTTPS/localhost, Security key vs Passkey, `userVerification: "discouraged"` until PIN, `attestation: "none"`, BOOTSEL prompt/LED wait, pointer to udev instructions in `building.md` plus `plugdev` fallback, links to `ctap-support.md`, `demos/conformance.md`, `demos/milestone3_ctap2.md`); `## 3. Using as a backup key` (secondary/backup use cases, limits bullets: flash not SE, no secure boot/attestation, lost board loses Passkeys/keep another authenticator and reproducible source/UF2, 8 slots/user caps/PIN protocol 1/no credential management/large blobs/biometric UV, PIN set `4..63` with `fido2-token -S`/change `-C`/8 failures block until reset/`LEFT(SHA-256(PIN),16)` no salt, reset unplug-replug then `-R` within 10 s + BOOTSEL wipes credentials/PIN; links to `security-notes.md` and `architecture.md`); `## 4. Troubleshooting` table covering device not listed (`lsusb -d 1209:0001`, cable/port, udev), permission denied `/dev/hidrawN` (configure udev in building.md, reload/trigger, replug, check plugdev/uaccess), `caps: 0x01 (wink, nocbor, msg)` GetInfo failure/re-flash, browser not seeing key (HTTPS/localhost, restart after udev, BOOTSEL), LED no blink (re-flash/`demos/ctaphid_ping.sh`), PIN blocked/reset window/SDK missing/credential management unsupported; raw CTAPHID check `FDRP2040_HID="$DEV" ./demos/ctaphid_ping.sh`; manual checks links. |
| `docs/architecture-PT.md` | Portuguese counterpart with matching headings: `# Arquitetura`; `## Camadas`; `## USB e CTAPHID`; `## Comandos CTAP2`; `## Credenciais`; `### Não residentes`; `### Residentes (Passkeys)`; `## Mapa de memória e flash`; `## Fora de escopo`; same technical facts. |
| `docs/building-PT.md` | Portuguese counterpart: `# Build`; `## Pré-requisitos`; `## Dependências locais (`make setup`)`; `## Build e gravação`; `## Alvos do Make`; `## Regra udev`; `## Configuração CMake`; `## Testes host e quality`; same tables, manual udev command/rule, no installer/package statement. |
| `docs/ctap-support-PT.md` | Portuguese counterpart: `# Suporte CTAP`; `## Comandos CTAPHID (relatórios HID IN/OUT de 64 bytes)`; `## Comandos CTAP2`; `### Resposta do `authenticatorGetInfo``; `### Subcomandos ClientPIN (protocolo 1)`; `## Limites de credenciais`; `## authenticatorReset`; `## Status de erro usados`; `## Fora de escopo`; same command/status values. |
| `docs/security-notes-PT.md` | Portuguese counterpart with **Use por sua conta e risco** disclaimer; headings `# Notas de segurança`; `## Limite de confiança de hardware`; `## Atestação`; `## Presença do usuário e reset`; `## Persistência e desgaste de flash`; `## PIN e fronteiras criptográficas`; `## Não implementado / limites conhecidos`; same technical boundaries. |
| `docs/user-guide-PT.md` | Portuguese counterpart: `# Guia do usuário` with **Use por sua conta e risco**; `## 1. Build e gravação`; `## 2. Registrar e entrar em um site`; `## 3. Usando como chave de backup`; `## 4. Troubleshooting`; same workflows, limits, PIN/reset guidance, udev pointer, troubleshooting table. |

### Cross-link and consistency rules

- Relative links from `README.md` must resolve to `docs/building.md`, `docs/architecture.md`, `docs/building.md`, `docs/ctap-support.md`, `docs/security-notes.md`, `docs/user-guide.md`, and `LICENSE`; `README-PT.md` links must resolve to all `*-PT.md` counterparts and `LICENSE`.
- `docs/user-guide.md` links to `building.md`, `ctap-support.md`, `security-notes.md`, `architecture.md`, `../demos/conformance.md`, and `../demos/milestone3_ctap2.md`; `docs/user-guide-PT.md` mirrors with PT docs and the same demo links. All targets exist.
- Product string, VID/PID defaults, command/status codes, limits (8 channels, 1200 max message, 8 PIN retries, 10 s reset, 8 resident slots, user caps), and demos referenced must match `000`–`007`.
- No `install`/`package`/`.deb` target or tracked udev rule is advertised; udev setup appears as manual instructions in `docs/building.md` and `docs/building-PT.md` only, with README/user-guide pointers.

## Acceptance

- `README.md` and `README-PT.md` contain the required heading sets in order, are non-empty beyond stubs, have matching H1/H2/H3 structure, and include the backup-key subsection and explicit risk disclaimer in both languages.
- All ten `docs/` files exist and are non-empty; EN/PT pairs have identical heading levels/order and cover the same technical topics.
- Relative links listed in Behavior resolve to existing files; no README `docs/` link is broken.
- Human checkpoint: a reader can follow `docs/building.md` (setup/build/flash + manual udev) and then `demos/conformance.md` without information available only in chat history.
- No firmware behavior change; `make quality` still passes.

## Out of scope

- Formal FIDO Alliance certification paperwork.
- Translating `specs/` (specs remain English-only).
- New protocol features or changes to firmware code/tests.
- Packaging or installer documentation beyond the explicit statement that none is provided.

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 008.1 Expand `README.md` — replace the stub with the full English README covering Highlights, Prerequisites, Installation, Usage, backup-key guidance with risk disclaimer, Configuration, Project Layout, Development, License, and all docs/demo links; locked by heading/structure and link review.
- [ ] 008.2 Expand `README-PT.md` — mirror the full English README in Brazilian Portuguese with matching section structure and links to `*-PT.md` docs; locked by bilingual parity review.
- [ ] 008.3 Architecture guide (EN) — add `docs/architecture.md` with layers, USB/CTAPHID, CTAP2, credential layouts, flash map, and out-of-scope limits; locked by content and link review.
- [ ] 008.4 Building guide (EN) — add `docs/building.md` with prerequisites, pinned local setup, build/flash, make targets, manual udev rule instructions (no package/installer), CMake variables, and test/quality flow; locked by content/heading review.
- [ ] 008.5 CTAP support guide (EN) — add `docs/ctap-support.md` with exact CTAPHID/CTAP2 command tables, GetInfo/ClientPIN tables, limits, reset, errors, and out-of-scope list; locked by consistency with `000`–`007`.
- [ ] 008.6 Security notes (EN) — add `docs/security-notes.md` with risk disclaimer and hardware, attestation, presence/reset, flash/wear, PIN/crypto boundaries, and known limits; locked by content review.
- [ ] 008.7 User guide (EN) — add `docs/user-guide.md` with build/flash, WebAuthn registration, backup-key guidance, troubleshooting, udev pointers, and risk disclaimer; locked by content/link review.
- [ ] 008.8 Architecture guide (PT) — add `docs/architecture-PT.md` mirroring `docs/architecture.md` headings and facts; locked by bilingual parity review.
- [ ] 008.9 Building guide (PT) — add `docs/building-PT.md` mirroring `docs/building.md`, including manual udev rule and no installer/package statement; locked by bilingual parity review.
- [ ] 008.10 CTAP support guide (PT) — add `docs/ctap-support-PT.md` mirroring `docs/ctap-support.md` command/status tables and limits; locked by bilingual parity review.
- [ ] 008.11 Security notes (PT) — add `docs/security-notes-PT.md` mirroring `docs/security-notes.md` and the Portuguese risk disclaimer; locked by bilingual parity review.
- [ ] 008.12 User guide (PT) — add `docs/user-guide-PT.md` mirroring `docs/user-guide.md` workflows, backup guidance, troubleshooting, and disclaimer; locked by bilingual parity review.
