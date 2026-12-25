# Milestone 4 — ClientPIN, resident credentials, and reset

Exercise the ClientPIN protocol 1, resident credentials (Passkeys), and
`authenticatorReset` flows with **libfido2 1.15.0** tools on a flashed
`fdrp2040` board. The host tests cover the protocol logic; every step below
requires a physical board and pressing **BOOTSEL** when the LED blinks.

## 0. Prerequisites

```bash
export PICO_SDK_PATH=/path/to/pico-sdk
make quality
make flash UF2_MOUNT=/media/$USER/RPI-RP2
```

Install libfido2 tools (`fido2-token`, `fido2-cred`, `fido2-assert`) and set:

```bash
DEV="$(fido2-token -L | cut -d: -f1)"
```

Confirm the device is visible:

```bash
fido2-token -L
fido2-token -I "$DEV"
```

Expected: `caps: 0x05 (wink, cbor, msg)`, versions including `FIDO_2_0`,
`options: rk: true, up: true, clientPin: false`, `maxMsgSize: 1200`,
`pin protocols: 1`.

## 1. Set PIN and inspect retries

```bash
fido2-token -S "$DEV"        # enter e.g. 123456 twice
fido2-token -I "$DEV"
```

Expected: `options` now includes `clientPin: true` and `pin retries: 8`.

Change the PIN (verify `pin retries` is restored to `8`):

```bash
fido2-token -C "$DEV"        # enter current PIN, then the new PIN twice
fido2-token -I "$DEV"
```

## 2. Non-resident credential with PIN verification

```bash
echo credential challenge | openssl sha256 -binary | base64 > /tmp/cred_param
echo example.com >> /tmp/cred_param
echo user name >> /tmp/cred_param
dd if=/dev/urandom bs=1 count=32 status=none | base64 >> /tmp/cred_param

fido2-cred -M -i /tmp/cred_param "$DEV" | fido2-cred -V -o /tmp/cred
```

`fido2-cred -M` prompts for the PIN on the first `PIN_REQUIRED` response and
retries with `pinUvAuthParam`; press BOOTSEL when the LED blinks. `/tmp/cred`
contains the credential id (first line) and PEM public key (remaining lines).

Assert and verify:

```bash
echo assertion challenge | openssl sha256 -binary | base64 > /tmp/assert_param
echo example.com >> /tmp/assert_param
head -1 /tmp/cred >> /tmp/assert_param
tail -n +2 /tmp/cred > /tmp/pubkey

fido2-assert -G -v -i /tmp/assert_param "$DEV" | fido2-assert -V /tmp/pubkey es256
```

`-v` prompts for the PIN and requests user verification; the assertion
authenticator data carries the UV flag.

## 3. Resident credential (Passkey)

`fido2-cred -M -r` creates a discoverable credential in an `rk_N` flash slot.
Its private seed is encrypted with `HMAC-SHA256(master_key, "rk-wrap")`.

```bash
echo resident challenge | openssl sha256 -binary | base64 > /tmp/rk_cred_param
echo example.com >> /tmp/rk_cred_param
echo resident user >> /tmp/rk_cred_param
dd if=/dev/urandom bs=1 count=32 status=none | base64 >> /tmp/rk_cred_param

fido2-cred -M -r -i /tmp/rk_cred_param "$DEV" | fido2-cred -V -o /tmp/rk_cred
tail -n +2 /tmp/rk_cred > /tmp/rk_pubkey
```

For a resident assertion, `fido2-assert -G -r` does not expect a credential id
in its input:

```bash
echo resident assertion challenge | openssl sha256 -binary | base64 > /tmp/rk_assert_param
echo example.com >> /tmp/rk_assert_param

fido2-assert -G -r -v -i /tmp/rk_assert_param "$DEV" > /tmp/rk_assert_out
head -4 /tmp/rk_assert_out | fido2-assert -V /tmp/rk_pubkey es256
```

With multiple resident credentials for the same `rpId`, the initial assertion
returns `numberOfCredentials` and `fido2-assert` fetches the rest with
`authenticatorGetNextAssertion`; each assertion block is five lines
(clientDataHash, rpId, authData, signature, user id).

## 4. Bad-PIN retry clamp (optional, destructive)

Use the non-resident credential from step 2:

```bash
fido2-assert -G -v -i /tmp/assert_param "$DEV"
```

Enter a wrong PIN repeatedly. Each failure returns `FIDO_ERR_PIN_INVALID` and
decrements `pin retries` (`fido2-token -I "$DEV"`); on the 8th failure the
device returns `FIDO_ERR_PIN_BLOCKED` and `pin retries: 0`. Further PIN
operations are refused until a reset.

## 5. Reset within 10 seconds of boot

1. Unplug and replug the board (or power-cycle it).
2. Within 10 seconds, run:

   ```bash
   fido2-token -R "$DEV"
   ```

3. Press BOOTSEL when the LED blinks (reset requires user presence inside the
   window; `fido2-token -R` does not ask for confirmation).

Expected: the command exits 0, the flash KV region is wiped, new `master_key`
and `aaguid` are generated, PIN state and `rk_*` slots are removed, and
`fido2-token -I "$DEV"` shows a **new AAGUID**, `clientPin: false`,
`pin retries: 8`, and `rk: true`.

If the window has already expired, the device returns
`FIDO_ERR_NOT_ALLOWED`; power-cycle and retry.

## Scope notes

- `fido2-token -L -r`, `-I -c`, and `-D` require CTAP2.1 credential management,
  which this firmware does not advertise (`FIDO_2_0` only); verify resident
  credentials through assertions as above.
- U2F/CTAP1 is not implemented; `CTAPHID_MSG` returns ISO7816 `0x6D00`.
- The flash format supports up to **8** `rk_N` slots and fixed user caps
  (user id 32 bytes, name/display name 16 bytes each).

## Dry-run notes

- Command syntax and flags checked against the `libfido2 1.15.0` reference
  tools (`fido2-token`, `fido2-cred`, `fido2-assert`).
- Host quality gate (`make quality`) covers `changePIN`, retry clamp,
  `getPINToken`, `pinUvAuthParam` enforcement, `rk` slots, enumeration, reset
  window, and response encoding.
- Hardware execution of this checklist remains the Milestone 4 human
  checkpoint.
