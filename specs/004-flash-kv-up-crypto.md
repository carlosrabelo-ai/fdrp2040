# 004 — Flash KV, user presence, and crypto HAL

- Status: `specified`
- Depends on: `001`, `002`, `003`

## Goal

After flashing, a contributor can observe flash persistence and user-presence/LED behavior via `demos/milestone2_check.md`, and `make test` passes CRC-32, SHA-256, HMAC-SHA256, AES-256-CBC, and P-256 vectors for the flash and crypto helpers used by later CTAP2 code.

## Invariants

From [000-constitution.md](000-constitution.md):

- Flash persistence region is the last 64 KiB: base `PICO_FLASH_SIZE_BYTES - 0x10000`, page size 256 bytes, superblock + append-only CRC-protected log with XIP-safe program/erase.
- No dynamic allocation in `src/`; `flash_kv.c` and crypto/board firmware files stay portable or are guarded/faked for host tests.
- MbedTLS is used only for SHA-256/SHA-224, HMAC-SHA256, and AES-256-CBC; micro-ecc provides `uECC_secp256r1`; entropy comes from `pico/rand.h` on firmware and `/dev/urandom` on host.
- User presence uses BOOTSEL via SRAM-safe QSPI CS code or active-low GPIO `FDRP2040_UP_GPIO`; debounce is 20 ms; LED provides wink and wait feedback.
- Modules: `fdrp2040/src/flash/crc32.c/.h`, `fdrp2040/src/flash/flash_kv.c/.h`, `fdrp2040/src/board/user_presence.c/.h`, `fdrp2040/src/crypto/crypto_hal.c/.h`, `fdrp2040/src/crypto/mbedtls_config.h`, `fdrp2040/src/crypto/mbedtls_config_host.h`.
- Host test doubles: `fdrp2040/tests/flash_kv_fake.c`, `fdrp2040/tests/user_presence_fake.c`.

## Behavior

### CRC-32 (`flash/crc32.h`, `flash/crc32.c`)

```c
uint32_t crc32(const uint8_t *data, size_t len);
```

- Implements IEEE CRC-32 (ISO-HDLC / Ethernet), reflected polynomial `0xEDB88320`, init `0xFFFFFFFF`, final XOR `~crc`.
- `data == NULL && len > 0` returns 0; `crc32(NULL, 0)` and `crc32("", 0)` return 0; standard vector `"123456789"` returns `0xCB F4 39 26`; four zero bytes return `0x2144DF1C`; `"a"` returns `0xE8B7BE43`.

### Flash KV (`flash/flash_kv.h`, `flash/flash_kv.c`)

```c
#define FLASH_KV_REGION_SIZE 0x10000u
#define FLASH_KV_KEY_MAX     16
#define FLASH_KV_VALUE_MAX   256

typedef enum {
    FLASH_KV_OK = 0,
    FLASH_KV_ERR_NOT_FOUND = 1,
    FLASH_KV_ERR_NOSPC = 2,
    FLASH_KV_ERR_CORRUPT = 3,
    FLASH_KV_ERR_PARAM = 4
} flash_kv_status_t;

void flash_kv_init(void);
flash_kv_status_t flash_kv_get(const char *key, uint8_t *val, size_t *val_len);
flash_kv_status_t flash_kv_set(const char *key, const uint8_t *val, size_t val_len);
flash_kv_status_t flash_kv_delete(const char *key);
flash_kv_status_t flash_kv_format(void);
```

**On-flash layout:** region base is `PICO_FLASH_SIZE_BYTES - FLASH_KV_REGION_SIZE`; page size is `FLASH_PAGE_SIZE` (256). Page 0 is the superblock (`uint32_t magic = 0x46535331` `'FSS1'`, `uint32_t version = 1`, `uint32_t generation`, `uint32_t crc` computed with `crc` field zeroed); record log starts at `base + 256` and ends at `base + 0x10000`.

**Record format:** header is `{uint32_t magic = 0x46524531 'FRE1', uint8_t flags, uint8_t key_len, uint16_t val_len}` followed by `key[key_len]`, `value[val_len]`, and `uint32_t crc` over header bytes + key + value; each record span is aligned up to 4 bytes and padded with `0xFF`. Flags are `0x01` live and `0x02` tombstone. Keys must be 1..16 bytes; values max 256 bytes; `set` validates key/value before append.

**Scanning and durability rules:**

- `walk_records` skips erased `0xFF` padding within a partially used page and continues at the next page boundary; an erased page-aligned prefix ends the log. It validates record magic/lengths/span bounds and returns `FLASH_KV_ERR_CORRUPT` on structural corruption.
- For a key lookup, a CRC-mismatched matching record marks the scan corrupt and **continues scanning**; a later valid live/tombstone record for the same key still wins. A valid tombstone yields `FLASH_KV_ERR_NOT_FOUND`; later live records continue to be considered. Latest valid live record wins. If a caller-provided value buffer is too small, `*val_len` is set to the required length and `FLASH_KV_ERR_PARAM` is returned. If `val` is NULL with non-NULL `val_len`, only the value length is returned.
- `page_flush` programs a full 256-byte page (trailing `0xFF` remains erased-looking) using `kv_flash_program`, which disables interrupts, calls `flash_range_program`, and restores interrupts; `kv_flash_erase` does the same around `flash_range_erase`. Internal page buffer starts as `0xFF`.
- `flash_kv_init` formats the region if the superblock magic/version/CRC is invalid or the log walk returns corruption; valid init scans to end, restores the page buffer/append cursor, and marks ready. `flash_kv_format` erases the region, writes a fresh generation-1 superblock, resets the append cursor to `base + 256`, and returns `FLASH_KV_OK`.
- `append_record` splits data across pages; when the region is full it returns `FLASH_KV_ERR_NOSPC`. `flash_kv_set` on `NOSPC` compacts and retries once; compaction collects up to 32 distinct live keys (latest valid live value wins; tombstoned keys drop), increments the superblock generation (or starts at 1 if invalid), erases the 64 KiB region, writes the new superblock, re-appends live records, and flushes the pending page; more than 32 distinct keys returns `FLASH_KV_ERR_NOSPC`. `flash_kv_delete` verifies the key exists, appends a tombstone; on `NOSPC` compacts and succeeds without another tombstone.
- `flash_kv_get` flushes a pending partial page before scanning so reads reflect just-written records. `flash_kv_set`, `get`, `delete`, `format` require ready/valid parameters; invalid key/pointers return `FLASH_KV_ERR_PARAM`; empty key or key length > 16 returns `FLASH_KV_ERR_PARAM`.
- Durable keys used by later specs: `master_key` (32 bytes), `aaguid` (16 bytes), `sign_count` (4-byte LE), `pin_hash` (16 bytes), `pin_retries` (1 byte), `rk_0`..`rk_7` (247 bytes), temporary `selftest` (4 bytes).

**Host test double (`tests/flash_kv_fake.c`):** in-memory table of 32 entries (`used`, NUL-terminated key of up to 16 chars, value up to 256 bytes, `val_len`), static ready flag persists for process lifetime; `flash_kv_init` sets ready without clearing; `flash_kv_format` clears table and sets ready; `flash_kv_get` validates ready/pointers, returns `NOT_FOUND` for missing key, `NOSPC` if caller buffer too small (setting required length), otherwise copies and returns `OK`; `flash_kv_set` validates ready, NULL key, NULL value with nonzero length, value >256, key length 0 or >16, updates existing or allocates up to 32 entries (`NOSPC` when full); `flash_kv_delete` validates ready/key, returns `NOT_FOUND` if absent, else zeroes entry and returns `OK`.

### User presence and LED (`board/user_presence.h`, `board/user_presence.c`)

```c
#ifndef FDRP2040_UP_GPIO
#define FDRP2040_UP_GPIO (-1)
#endif

typedef void (*up_poll_fn)(void);

void up_init(void);
void up_set_poll_function(up_poll_fn fn);
bool up_button_is_pressed(void);
bool up_wait_for_present(uint32_t timeout_ms);
void up_wink(uint32_t duration_ms);
uint32_t up_millis_since_boot(void);
```

- `up_init` configures onboard LED (`PICO_DEFAULT_LED_PIN`) as output low; when `FDRP2040_UP_GPIO >= 0`, configures that GPIO input with pull-up; resets debounce state and records start time. `up_button_is_pressed` lazily initializes if needed.
- Raw source: active-low GPIO when `FDRP2040_UP_GPIO >= 0`; otherwise BOOTSEL via QSPI CS index 1 using an SRAM-resident `__no_inline_not_in_flash_func` helper that temporarily overrides QSPI SS output enable low, delays ~1000 iterations, reads `sio_hw->gpio_hi_in` bit 1 (pressed when 0), restores override, and restores interrupts.
- Debounce: if raw differs from candidate, record new candidate/time; once stable for `UP_DEBOUNCE_MS = 20` ms, commit to stable state; `up_button_is_pressed` returns stable pressed flag. `up_millis_since_boot` returns `to_ms_since_boot(get_absolute_time())`.
- `up_wait_for_present(timeout_ms)`: loops; when pressed, turns LED off and returns true; timeout 0 means wait forever, otherwise returns false and LED off when elapsed >= timeout; toggles LED every 250 ms while waiting; invokes optional poll callback each iteration; calls `tight_loop_contents()`.
- `up_wink(duration_ms)`: default duration 200 ms when 0; toggles LED on 40 ms / off 40 ms until duration elapsed; leaves LED off.
- Host fake `tests/user_presence_fake.c`: `up_init` sets present=1; `up_set_poll_function` stores callback; `up_button_is_pressed` returns present; `up_wait_for_present` ignores timeout, invokes callback, returns present; `up_wink` no-op; `up_millis_since_boot` returns injected millis; test hooks `up_fake_set_millis(uint32_t)` and `up_fake_set_present(int)` exist for host tests.

### Crypto HAL and configurations (`crypto/crypto_hal.h`, `crypto/crypto_hal.c`, `mbedtls_config*.h`)

```c
void crypto_init(void);
int crypto_random(uint8_t *out, size_t len);
int crypto_sha256(const uint8_t *in, size_t in_len, uint8_t out[32]);
int crypto_hmac_sha256(const uint8_t *key, size_t key_len, const uint8_t *in, size_t in_len,
                       uint8_t out[32]);
int crypto_aes256_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
                              size_t len, uint8_t *out);
int crypto_aes256_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
                              size_t len, uint8_t *out);
int crypto_ecdsa_p256_sign(const uint8_t priv[32], const uint8_t hash[32], uint8_t sig_rs[64]);
int crypto_ecdsa_p256_verify(const uint8_t pub[64], const uint8_t hash[32],
                             const uint8_t sig_rs[64]);
int crypto_ecdh_p256(const uint8_t priv[32], const uint8_t peer_pub[64], uint8_t shared_xy[64]);
int crypto_p256_keypair(uint8_t priv[32], uint8_t pub[64]);
int crypto_p256_public_from_private(const uint8_t priv[32], uint8_t pub[64]);
```

- All return `0` on success, `-1` on failure. Parameter rules: NULL checks as implemented; `crypto_random` rejects NULL/len 0; `crypto_sha256` rejects NULL output or NULL input with nonzero length; HMAC rejects NULL key/output or NULL input with nonzero length; AES requires len multiple of 16 and copies IV before MbedTLS calls; ECDSA/ECDH/keypair/public-from-private reject NULLs and use `uECC_secp256r1()`.
- `crypto_init` registers `uECC_set_rng` bridge calling `crypto_random`; `crypto_random` on firmware fills from `get_rand_32()` bytes and on host reads `/dev/urandom` (returns failure on NULL/len 0 or short read). `crypto_ecdh_p256` zeroes 64-byte output and writes micro-ecc shared point X coordinate into first 32 bytes (rest zero). `crypto_p256_keypair` calls `uECC_make_key(pub, priv,...)`; `crypto_p256_public_from_private` calls `uECC_compute_public_key`.
- Firmware `mbedtls_config.h`: `MBEDTLS_NO_PLATFORM_ENTROPY`, `MBEDTLS_HAVE_ASM`, `MBEDTLS_PLATFORM_C`, `MBEDTLS_SHA256_C`, `MBEDTLS_SHA224_C`, `MBEDTLS_MD_C`, `MBEDTLS_AES_C`, `MBEDTLS_CIPHER_C`, `MBEDTLS_CIPHER_MODE_CBC`, `MBEDTLS_AES_ROM_TABLES`, `MBEDTLS_AES_FEWER_TABLES` only. Host `mbedtls_config_host.h`: `MBEDTLS_HAVE_ASM`, `MBEDTLS_PLATFORM_C`, `MBEDTLS_SHA224_C`, `MBEDTLS_SHA256_C`, `MBEDTLS_MD_C`, `MBEDTLS_AES_C`, `MBEDTLS_CIPHER_MODE_CBC`, includes `mbedtls/check_config.h`.
- CMake firmware compile definitions for micro-ecc: `uECC_PLATFORM=4`, `uECC_OPTIMIZATION_LEVEL=2`, secp160r1/192r1/224r1/256k1 disabled, secp256r1 enabled, `uECC_SUPPORT_COMPRESSED_POINT=0`; includes `src`, `src/usb`, `src/crypto`, `micro-ecc`, `qcbor/inc`, `qcbor/src`; links `third_party/micro-ecc/uECC.c` and Pico libraries `pico_stdlib`, `pico_unique_id`, `pico_rand`, `hardware_flash`, `pico_mbedtls`, `tinyusb_device`.

### Boot self-test and main integration

- `main` startup adds `up_init()`, `crypto_init()`, `boot_self_test()` before USB/CTAPHID; `boot_self_test` calls `flash_kv_init()`, generates 4-byte random nonce, writes/reads/compares key `selftest`, deletes it, and blinks LED: failure enters infinite 500 ms on/off loop; success does two 100 ms on/off blinks. Later specs add provisioning/ClientPIN initialization.
- `main` registers `ctaphid_set_millis_function(pico_millis)` (wrapping `up_millis_since_boot`), `ctaphid_set_wink_function(ctaphid_wink_bridge)` (calls `up_wink(250)`), `up_set_poll_function(up_usb_poll)` where `up_usb_poll` runs `tud_task()`, `ctaphid_usb_flush()`, `ctaphid_task()`; main loop calls `up_usb_poll()` and `up_button_is_pressed()` to advance debounce.
- CMake firmware target adds `flash/crc32.c`, `flash/flash_kv.c`, `board/user_presence.c`, `crypto/crypto_hal.c`, and micro-ecc sources.

### Milestone 2 demo (`demos/milestone2_check.md`)

- Documents flash flow, boot LED double-blink pass (slow blink = fail), optional CTAPHID WINK test using report-ID-prefixed `0x00` writes, and host vectors `test_flash_kv_crc32`, `test_crypto_sha256_vectors`, `test_crypto_hmac_sha256_vectors`, `test_crypto_aes256_cbc_roundtrip`, `test_crypto_p256_sign_verify`; no CDC console.

## Acceptance

- Host tests: `test_flash_kv_crc32` (`test_flash_kv_crc32.cpp`), `test_crypto_sha256_vectors` (`test_crypto_sha256.cpp`), `test_crypto_hmac_sha256_vectors` (`test_crypto_hmac.cpp`), `test_crypto_aes256_cbc_roundtrip` (`test_crypto_aes.cpp`), `test_crypto_p256_sign_verify` (`test_crypto_p256.cpp`); host harness compiles `flash_kv_fake.c`/`user_presence_fake.c` when present.
- Firmware: `make build` / `make quality` link `flash_kv`, `user_presence`, `crypto_hal`, and `micro-ecc`; `make check` skips the firmware-only files as documented.
- Human checkpoint (Milestone 2): follow `demos/milestone2_check.md` — power-cycle shows the boot self-test double blink, and sending CTAPHID WINK produces LED activity (`up_wink(250)`).
- `make quality` remains green.

## Out of scope

- QCBOR integration, CBOR helpers, provisioning, GetInfo, credentials, and CTAP2 dispatch (`005`).
- ClientPIN protocol and PIN-gated CTAP2 commands (`006`).
- Resident key slots and Reset (`007`).
- Full public documentation (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 004.1 CRC-32 helper — add `src/flash/crc32.c`/`.h` with ISO-HDLC vectors and `test_flash_kv_crc32`; locked by that test.
- [ ] 004.2 Flash KV store — implement `src/flash/flash_kv.c`/`.h` with superblock, CRC-protected append log, erased-padding scan, latest-valid semantics, compaction, and XIP-safe flash access; locked by `make build`.
- [ ] 004.3 Flash KV host fake — add `tests/flash_kv_fake.c` with the documented in-memory API and include it in `.make/test.sh` host sources; locked by `make test` compiling the fake object.
- [ ] 004.4 MbedTLS configuration and SHA-256 wrapper — add `src/crypto/mbedtls_config.h`, `src/crypto/mbedtls_config_host.h`, `crypto_init`, `crypto_sha256`, and `tests/test_crypto_sha256.cpp`; locked by `test_crypto_sha256_vectors` and `make quality`.
- [ ] 004.5 HMAC-SHA256 wrapper — add `crypto_hmac_sha256` and `tests/test_crypto_hmac.cpp`; locked by `test_crypto_hmac_sha256_vectors`.
- [ ] 004.6 AES-256-CBC wrappers — add `crypto_aes256_cbc_encrypt`/`decrypt` with multiple-of-16 validation and `tests/test_crypto_aes.cpp`; locked by `test_crypto_aes256_cbc_roundtrip`.
- [ ] 004.7 micro-ecc P-256 and CSPRNG — link `third_party/micro-ecc/uECC.c` with secp256r1-only flags and implement `crypto_random`, keypair, public-from-private, ECDSA sign/verify, and ECDH plus `tests/test_crypto_p256.cpp`; locked by `test_crypto_p256_sign_verify` and `make build`.
- [ ] 004.8 Boot self-test — add boot flash/RNG write-read-delete test and LED pass/fail patterns to `src/main.c`; locked by hardware double-blink per `demos/milestone2_check.md`.
- [ ] 004.9 User presence and WINK integration — implement `board/user_presence.c`/`.h`, 20 ms debounce, BOOTSEL/GPIO input, LED wait/wink behavior, and main millis/wink/poll wiring; locked by hardware WINK check and `make build`.
- [ ] 004.10 User presence host fake — add `tests/user_presence_fake.c` with the documented fake API/test hooks and include it in `.make/test.sh` host sources; locked by `make test` compiling the fake object.
- [ ] 004.11 Milestone 2 demo — add `demos/milestone2_check.md` with flash, LED self-test, report-ID WINK script, and host vector commands; locked by file content matching Acceptance.
