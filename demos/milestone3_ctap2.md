# Milestone 3 — CTAP2 GetInfo, MakeCredential, GetAssertion

Confirm libfido2 can talk CTAP2 over HID: `fido2-token -I`, then a non-resident `fido2-cred` / `fido2-assert` pair with user presence (BOOTSEL by default).

Requires a flashed board from `make build` / `make flash` (see `demos/usb_enum.md`). Host vectors for this milestone are already covered by `make quality`.

## 0. Prerequisites

```bash
export PICO_SDK_PATH=/path/to/pico-sdk
make quality
make flash UF2_MOUNT=/media/$USER/RPI-RP2
```

Install libfido2 tools (`fido2-token`, `fido2-cred`, `fido2-assert`) on the host.

```bash
fido2-token -L
```

Use the printed path (often `/dev/hidrawN`) as `<dev>` below. When asked for user presence, press **BOOTSEL**.

Do **not** pass resident-key options (`fido2-cred -r`) — `rk` is rejected until Milestone 4.

## 1. Mid-spec checkpoint — GetInfo

```bash
fido2-token -I <dev>
```

Expect at least:

- versions including `FIDO_2_0` (and `U2F_V2`)
- `maxMsgSize` **1200**
- a 16-byte AAGUID

Power-cycle the board and run `-I` again: the AAGUID must be **unchanged**.

## 2. MakeCredential (non-resident)

Build a credential parameter file, then make and verify (tap BOOTSEL when prompted):

```bash
echo credential challenge | openssl sha256 -binary | base64 > /tmp/cred_param
echo example.com >> /tmp/cred_param
echo user name >> /tmp/cred_param
dd if=/dev/urandom bs=1 count=32 status=none | base64 >> /tmp/cred_param

fido2-cred -M -i /tmp/cred_param <dev> | fido2-cred -V -o /tmp/cred
```

Pass: exit status 0 and `/tmp/cred` holds the credential id plus public key (see `fido2-cred(1)` output format).

Attestation is packed self-attestation (credential key; no `x5c`).

## 3. GetAssertion

Assert with the non-resident credential from step 2 (tap BOOTSEL again):

```bash
echo assertion challenge | openssl sha256 -binary | base64 > /tmp/assert_param
echo example.com >> /tmp/assert_param
head -1 /tmp/cred >> /tmp/assert_param
tail -n +2 /tmp/cred > /tmp/pubkey

fido2-assert -G -i /tmp/assert_param <dev> | fido2-assert -V /tmp/pubkey es256
```

Pass: verification exits 0. A second successful assert should advance the global signature counter in authenticator data.

## 4. Host checks (no hardware)

Already covered by `make test` / `make quality`:

- `test_cbor_getinfo_roundtrip`
- `test_provision_persists_aaguid`
- `test_cred_derive_deterministic`
- `test_make_credential_reject_rk`

## Explicit non-goals

- ClientPIN, resident Passkeys, `authenticatorReset` — Milestone 4.
- Deep public docs / bilingual README expansion — documentation milestone.
