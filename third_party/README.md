# Third-party sources

Vendored libraries linked into the firmware (static only; no heap APIs).

| Path | Purpose |
| --- | --- |
| `micro-ecc/` | ECDSA/ECDH P-256 (`uECC_secp256r1`) for Cortex-M0+ Thumb |
| `qcbor/` | CBOR encode/decode (RFC 8949) with caller-owned buffers; no heap |
