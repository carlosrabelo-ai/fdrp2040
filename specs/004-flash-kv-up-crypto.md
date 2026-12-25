# 004 — Flash KV, user presence, and crypto HAL

- Status: `done`
- Depends on: `001`, `002`, `003`

## Goal

After flashing, a contributor can confirm flash persistence and user-presence/LED behavior via `demos/milestone2_check.md`, and `make test` passes SHA-256/HMAC/CRC vectors for the crypto and flash helpers used by later CTAP2 code.

## Invariants

From [000-constitution.md](000-constitution.md):

- Persistence base: `PICO_FLASH_SIZE_BYTES - 0x10000` (64 KiB region).
- Flash erase/program uses `__not_in_flash_func`, `save_and_disable_interrupts`, and XIP-safe sequencing.
- No `malloc`/`free`/`new` in `src/`.
- Crypto: MbedTLS only for SHA-256, HMAC-SHA256, AES-256-CBC; micro-ecc for `uECC_secp256r1`; entropy via `pico/rand.h` / ROSC.
- Modules: `src/flash/flash_kv.*`, `src/board/user_presence.*`, `src/crypto/crypto_hal.*`.
- Third-party trees: `third_party/micro-ecc/` is a local git-ignored checkout fetched by `make setup` and linked; MbedTLS comes from the local Pico SDK.

## Behavior

### Flash KV (`flash_kv.h`)

```c
#define FLASH_KV_REGION_SIZE   0x10000u
#define FLASH_KV_KEY_MAX       16
#define FLASH_KV_VALUE_MAX     256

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
flash_kv_status_t flash_kv_format(void); /* erase managed region and write empty superblock */
```

- On-disk records include a CRC32 over key+value metadata; `flash_kv_get` rejects mismatched CRC with `FLASH_KV_ERR_CORRUPT`.
- Basic wear-leveling: append-friendly log or slot rotation within the 64 KiB region so updates do not erase the same sector on every write when free space remains; when compaction is required, erase+rewrite is performed under the XIP-safe discipline above.
- Keys used by later specs (names are normative):
  - `master_key` — 32 bytes
  - `aaguid` — 16 bytes
  - `sign_count` — 4 bytes (uint32 LE global assertion counter for `005`)
  - `pin_hash` / `pin_retries` — ClientPIN state (`006`)
  - `rk_N` — resident credential slots (`006`)

### Boot self-test (hardware-observable without CDC)

On every boot after `flash_kv_init` and `crypto_init`:

1. Write key `selftest` with a 4-byte nonce from `crypto_random`, read it back, compare.
2. If OK: onboard LED performs two short blinks, then idle.
3. If fail: onboard LED performs a continuous slow blink (≈1 Hz) until reset.
4. Delete or overwrite `selftest` after success so it does not collide with protocol keys long-term (or use a reserved key cleared after the check).

This self-test is the primary flash+RNG hardware checkpoint for Milestone 2.

### User presence (`user_presence.h`)

```c
void up_init(void);
bool up_button_is_pressed(void);      /* raw debounced level */
bool up_wait_for_present(uint32_t timeout_ms); /* true if presence seen */
void up_wink(uint32_t duration_ms);   /* LED pattern */
uint32_t up_millis_since_boot(void);  /* for Reset window in 006 */
```

- Default: read BOOTSEL via QSPI CS using SRAM-resident code (`hardware/structs/ioqspi.h` pattern); CMake option `FDRP2040_UP_GPIO` selects an alternate GPIO when set to a non-negative pin number.
- Debounce window: ≥ 20 ms stable samples before reporting a press edge.
- `CTAPHID_WINK` from `003` must call `up_wink` once this module exists.

### Crypto HAL (`crypto_hal.h`)

```c
void crypto_init(void); /* seed CSPRNG from hardware entropy */

int crypto_random(uint8_t *out, size_t len);

int crypto_sha256(const uint8_t *in, size_t in_len, uint8_t out[32]);
int crypto_hmac_sha256(const uint8_t *key, size_t key_len,
                       const uint8_t *in, size_t in_len, uint8_t out[32]);

int crypto_aes256_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16],
                              const uint8_t *in, size_t len, uint8_t *out);
int crypto_aes256_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16],
                              const uint8_t *in, size_t len, uint8_t *out);

int crypto_ecdsa_p256_sign(const uint8_t priv[32], const uint8_t hash[32],
                           uint8_t sig_rs[64]);
int crypto_ecdsa_p256_verify(const uint8_t pub[64], const uint8_t hash[32],
                             const uint8_t sig_rs[64]);
int crypto_ecdh_p256(const uint8_t priv[32], const uint8_t peer_pub[64],
                     uint8_t shared_xy[64]);
int crypto_p256_keypair(uint8_t priv[32], uint8_t pub[64]);
```

- Return `0` on success, non-zero on failure.
- AES length must be a multiple of 16; buffers non-overlapping unless documented otherwise.
- micro-ecc linked with `uECC_secp256r1` and ARM Thumb optimizations suitable for Cortex-M0+.
- `crypto_init` must be called once at boot before any random or keygen use.

### Vendor integration

- `third_party/micro-ecc/` sources added to the firmware CMake target with the required `uECC_*` compile definitions.
- MbedTLS enabled through Pico SDK for the listed primitives only.

### Demo

- `demos/milestone2_check.md` lists: flash firmware → observe boot self-test LED → run CTAPHID WINK (via `demos/ctaphid_ping.sh` extension or documented command) → confirm LED wink; notes that full crypto correctness is locked by host vectors + later CTAP2.

## Acceptance

- Host tests:
  - `test_flash_kv_crc32`
  - `test_crypto_sha256_vectors`
  - `test_crypto_hmac_sha256_vectors`
  - `test_crypto_aes256_cbc_roundtrip` (host MbedTLS or wrapper)
  - `test_crypto_p256_sign_verify` (host micro-ecc build)
- Firmware: `make build` / `make quality` link flash_kv, user_presence, crypto_hal, and micro-ecc.
- Human checkpoint (Milestone 2): follow `demos/milestone2_check.md` — boot self-test double-blink succeeds after power cycle; `CTAPHID_WINK` blinks the LED. No CDC required.

## Out of scope

- QCBOR and CTAP2 authenticator methods (`005`).
- ClientPIN protocol wiring, resident slots semantics beyond key names, Reset policy (`006`).
- Documentation (`007`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [x] 004.1 CRC32 helper — add CRC32 implementation and vectors; locked by `test_flash_kv_crc32`.
- [x] 004.2 Flash KV store — implement `flash_kv_init`/`get`/`set`/`delete`/`format` with CRC-protected records and XIP-safe program/erase; locked by `make build`.
- [x] 004.3 Boot self-test — run flash+RNG self-test at boot with LED pass/fail patterns; locked by hardware observation per `demos/milestone2_check.md`.
- [x] 004.4 User presence — implement BOOTSEL/GPIO debounce and `up_wink`; wire `CTAPHID_WINK` to `up_wink`; locked by hardware wink check.
- [x] 004.5 Fetch micro-ecc — fetch local `third_party/micro-ecc` checkout via `make setup` and link `uECC_secp256r1` into the firmware target; locked by `make build`.
- [x] 004.6 SHA-256 and HMAC-SHA256 — implement wrappers on MbedTLS; locked by `test_crypto_sha256_vectors` and `test_crypto_hmac_sha256_vectors`.
- [x] 004.7 AES-256-CBC — implement encrypt/decrypt wrappers; locked by `test_crypto_aes256_cbc_roundtrip`.
- [x] 004.8 P-256 and CSPRNG — implement keygen, ECDSA, ECDH, and `crypto_random`; locked by `test_crypto_p256_sign_verify` and `make quality`.
- [x] 004.9 Milestone 2 demo — add `demos/milestone2_check.md`; locked by file presence matching Acceptance.
