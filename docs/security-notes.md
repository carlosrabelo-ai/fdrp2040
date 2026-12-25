# Security notes

This firmware is a development/hobby FIDO2 authenticator, not a certified
security product. **Use at your own risk**: it is provided "as is", without
warranty or guarantee of security, reliability, or fitness for a particular
purpose. Understand the boundaries below before relying on it.

## Hardware trust boundary

- There is **no Secure Element or OTP**. The RP2040 runs the firmware from
  external SPI flash; the master key, AAGUID, PIN hash, resident credentials,
  and counters are stored in the last 64 KiB of that same flash.
- Anyone with physical access to the board can dump or modify flash, attach a
  debug probe, or run custom firmware. There is no secure boot, attestation
  certificate chain, or tamper resistance.
- The default USB VID/PID is the pid.codes-compatible `0x1209`/`0x0001`; it
  identifies the device only as `fdrp2040 FIDO2 Key`.

## Attestation

- MakeCredential uses **packed self-attestation**: the credential key signs
  `authenticatorData || clientDataHash` (`alg = -7`, no `x5c` chain). Relying
  parties cannot use it to prove a specific device model; treat it as no
  attestation.
- Only ES256 (`-7`) is offered; other algorithms return
  `CTAP2_ERR_UNSUPPORTED_ALGORITHM`.

## User presence and reset

- User presence is the BOOTSEL button read through QSPI CS in SRAM-resident
  code with a ≥20 ms debounce, or an optional active-low GPIO selected by
  `FDRP2040_UP_GPIO`. The onboard LED blinks while waiting for presence and for
  WINK.
- `authenticatorReset` is allowed only within 10 seconds after boot
  (`up_millis_since_boot() <= 10000`) and requires a presence gesture. It
  formats the flash KV region, regenerates the master key and AAGUID, clears
  PIN state and resident slots, and resets `sign_count`. Holding BOOTSEL while
  plugging in enters the RP2040 bootloader instead.
- Presence only proves someone pressed the button; it is not a defense against
  a host that already controls the USB connection.

## Flash persistence and wear

- Managed region: last 64 KiB of SPI flash (`PICO_FLASH_SIZE_BYTES - 0x10000`),
  with a 256-byte superblock and an append-only log of CRC32-protected records.
  Full pages are programmed and compaction rewrites live records. Erase and
  program run with interrupts disabled from SRAM (`__not_in_flash_func`), and
  XIP is not executing from the same flash while it is programmed.
- The log scanner skips erased `0xff` padding between pages, so records remain
  readable across partial-page flushes and reboots.
- Non-resident credentials are derived deterministically from `master_key` and
  stored nowhere; registration does not write flash.
- Resident private seeds are encrypted with AES-256-CBC using
  `HMAC-SHA256(master_key, "rk-wrap")[0..31]` and a random per-slot IV. This
  protects seeds from casual flash inspection but not from an attacker who
  extracts `master_key`, which is stored in the same flash region.
- The PIN is stored as `LEFT(SHA-256(PIN), 16)` in `pin_hash`; no salt is
  applied, per CTAP ClientPIN protocol 1. Retry state is persisted in
  `pin_retries`.
- The boot self-test writes/reads/deletes a random `selftest` record and blinks
  twice on success (or slow-blinks forever on failure) before USB starts.

## PIN and cryptographic boundaries

- ClientPIN uses protocol 1 only: ephemeral P-256 key agreement, shared secret
  `SHA-256(Z)`, AES-256-CBC with zero IV, and HMAC-SHA-256 truncated to 16
  bytes for `pinUvAuthParam`. There is no PIN protocol 2.
- `pinUvAuthToken` is 32 random bytes retained in RAM; it is invalidated by a
  new getPINToken, setPIN, changePIN, or reset. The key-agreement keypair is
  regenerated at each boot.
- PIN attempts are clamped at 8 failures and block further PIN operations until
  reset. Successful changePIN restores the counter to 8.
- MbedTLS is used only for SHA-256, HMAC-SHA-256, and AES-256-CBC. No TLS,
  X.509, or MbedTLS heap APIs are used. QCBOR runs with caller-owned static
  buffers; micro-ecc provides P-256 ECDSA/ECDH. CSPRNG output comes from
  `pico/rand.h` (ROSC).
- No dynamic allocation (`malloc`/`calloc`/`realloc`/`free`/`new`/`delete`) is
  used in firmware `src/`.

## Not implemented / known limits

- U2F/CTAP1 is not implemented; `CTAPHID_MSG` always returns ISO7816 `0x6D00`.
- No CTAP 2.1 credential management, large blobs, biometric UV, configuration
  commands, or extensions such as `hmac-secret`.
- Resident slots are fixed at 8; user metadata is truncated (user id 32 bytes,
  name/display name 16 bytes each) and signature counters are uint32.
- Flash wear is bounded by the KV append log/compaction, not by a FCU or
  dedicated file system; avoid unnecessary reset/registration loops.
