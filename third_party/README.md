# Third-party sources

External dependencies are kept as project-local, git-ignored checkouts fetched by `make setup`. No third-party source is committed to this repository.

| Path | Fetched by `make setup` | Purpose |
| --- | --- | --- |
| `micro-ecc/` | master commit `13d27b5c093ff99246b87bad0b4e496afcd5fa41` | ECDSA/ECDH P-256 (`uECC_secp256r1`) for Cortex-M0+ Thumb |
| `qcbor/` | tag `v1.7.1` | CBOR encode/decode (RFC 8949) with caller-owned buffers; no heap |
| `pico-sdk/` | tag `2.1.1` with submodules | Pico SDK, TinyUSB, and MbedTLS |

Related local-only files outside this directory:

- `fdrp2040/lib/catch.hpp` — Catch2 v2.13.10 single header downloaded by `make setup`
- `pico_sdk_import.cmake` — copied from the local Pico SDK by `make setup`
