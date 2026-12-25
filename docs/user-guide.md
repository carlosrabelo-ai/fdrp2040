# User guide

Practical guide for flashing, using, and understanding the limits of
`fdrp2040` as a FIDO2/CTAP2 security key. **Use at your own risk**: the project
is provided "as is", without warranty or guarantee of security, reliability,
or fitness for a particular purpose.

## 1. Build and flash

```bash
make setup
make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2   # board in BOOTSEL mode
```

See [building.md](building.md) for local dependency setup, CMake variables,
and all make targets. After flashing, the board re-enumerates as
`fdrp2040 FIDO2 Key` (VID:PID `1209:0001` by default). On Linux you can check:

```bash
lsusb -d 1209:0001
fido2-token -L
DEV="$(fido2-token -L | cut -d: -f1)"
fido2-token -I "$DEV"
```

Expected `-I` output: `caps: 0x05`, version `FIDO_2_0`, a 16-byte AAGUID,
`options: rk, up, ...`, `maxmsgsiz: 1200`, and `pin protocols: 1`.

## 2. Register and sign in on a website

Serve the site over HTTPS (or `http://localhost` for tests) and use WebAuthn:

- Choose **Security key** for a non-resident credential, or a Passkey flow for
  a discoverable/resident credential.
- Use `userVerification: "discouraged"` until a PIN is set, and
  `attestation: "none"` (self-attestation is not trusted).
- When the browser prompts, press BOOTSEL briefly; the LED blinks while the
  firmware waits for presence.
- If Linux permissions prevent detection, configure the udev rule described in
  the udev section of [building.md](building.md), then reconnect the key and
  restart the browser. If `uaccess` is unavailable, add your user to `plugdev`
  (`sudo usermod -aG plugdev "$USER"`) and relogin.

See [ctap-support.md](ctap-support.md) for supported commands and limits, and
[demos/conformance.md](../demos/conformance.md) for libfido2 PIN, resident-key,
and reset commands.

## 3. Using as a backup key

`fdrp2040` is a practical **secondary/backup authenticator** for accounts that
already have another key or recovery factor enrolled. It is not a replacement
for a certified hardware key on high-value accounts.

Good use cases:

- A spare key kept at home while a commercial key is on your keyring.
- A reproducible test/development authenticator for WebAuthn, CTAP2, and
  `fido2-*` tooling.
- Secondary key for services that let you register multiple security keys.

Limits to plan around:

- **Flash, not a Secure Element:** `master_key`, PIN state, AAGUID, and resident
  credentials are in external SPI flash. Physical access can dump or rewrite
  them; do not leave the board in an untrusted USB port.
- **No secure boot/attestation:** anyone who can flash the RP2040 can replace
  the firmware; packed self-attestation proves nothing about the vendor/model.
- **Resident keys live on the board:** a lost, reset, or damaged board loses its
  Passkeys; keep another authenticator enrolled for important accounts and
  keep the source/UF2 reproducible.
- **Limits:** 8 resident slots, user id 32 bytes, name/display 16 bytes each,
  ClientPIN protocol 1 only, no credential management/large blobs/biometric UV.
- **PIN:** set a PIN (4..63 bytes) with `fido2-token -S`, change it with `-C`,
  and remember that 8 wrong attempts block PIN operations until
  `authenticatorReset` within 10 seconds of boot. The PIN is stored as
  `LEFT(SHA-256(PIN), 16)` without a salt, per protocol 1.
- **Reset:** unplug/replug, then run `fido2-token -R <dev>` within 10 seconds
  and press BOOTSEL when the LED blinks. This wipes all credentials and PIN
  state.

Full threat model and implementation notes: [security-notes.md](security-notes.md)
and [architecture.md](architecture.md).

## 4. Troubleshooting

| Symptom | Check |
| --- | --- |
| `fido2-token -L` does not list the device | `lsusb -d 1209:0001`; physical USB cable/port; udev rule |
| Permission denied opening `/dev/hidrawN` | Configure the udev rule in [building.md](building.md), reload/trigger udev, replug; check `plugdev`/`uaccess` |
| `-I` prints `caps: 0x01 (wink, nocbor, msg)` | `GetInfo` failed; check AAGUID/flash state and re-flash the latest UF2 |
| Browser does not see the key | HTTPS/localhost secure context; browser restarted after udev rule; press BOOTSEL when prompted |
| LED does not blink on touch prompt | Firmware not responding or old build; re-flash; check `demos/ctaphid_ping.sh` |
| PIN operations blocked | 8 failures reached; power-cycle and run reset within 10 s |
| Reset returns not allowed | Run it within 10 seconds after boot; press BOOTSEL when LED blinks |
| Build can't find the Pico SDK | `make setup`, or export a valid `PICO_SDK_PATH` |
| `fido2-token -L -r`/`-I -c`/`-D` fail | CTAP 2.1 credential management is not implemented; use assertions |

For raw CTAPHID checks:

```bash
FDRP2040_HID="$DEV" ./demos/ctaphid_ping.sh
```

For full manual hardware checks, follow [demos/conformance.md](../demos/conformance.md)
and [demos/milestone3_ctap2.md](../demos/milestone3_ctap2.md).
