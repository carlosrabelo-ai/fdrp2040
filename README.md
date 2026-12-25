# fdrp2040

FIDO2/CTAP2 authenticator firmware for the Raspberry Pi RP2040.

## Highlights

- FIDO2/CTAP2 over USB HID on RP2040 with CTAPHID framing (INIT, PING, WINK, CANCEL, keep-alive)
- `authenticatorGetInfo`, non-resident and resident `MakeCredential`, `GetAssertion`, and `GetNextAssertion` over `CTAPHID_CBOR`
- ClientPIN protocol 1 (`getRetries`, `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken`) with `pinUvAuthParam` enforcement
- Resident Passkeys in flash slots with encrypted private seeds, plus `authenticatorReset` in the 10-second boot window
- Deterministic non-resident credential derivation with packed self-attestation (ECDSA P-256)
- Zero-heap firmware design with HID-only TinyUSB in production
- Pico SDK CMake build with a Make orchestrator and host Catch2 tests

## Prerequisites

- Raspberry Pi Pico SDK (`PICO_SDK_PATH`), or let `make setup` fetch all local third-party dependencies (Pico SDK, QCBOR, micro-ecc, Catch2) into git-ignored paths
- Arm embedded toolchain (`arm-none-eabi-gcc`)
- CMake 3.13+
- Optional: `libfido2` tools (`fido2-token`, `fido2-cred`, `fido2-assert`), `clang-format`, `cppcheck`

## Installation

```bash
make setup            # download/fetch local dependencies (all git-ignored)
make build            # or export PICO_SDK_PATH=/path/to/pico-sdk first
make flash UF2_MOUNT=/media/$USER/RPI-RP2   # with the board in BOOTSEL mode
```

This project does not provide a system-wide binary installer or `.deb` package;
build, flash, and run from the checkout. For non-root HID access
(`fido2-token`, browsers), configure the udev rule described in
[docs/building.md](docs/building.md).

Flash the UF2 to the board in BOOTSEL mode (see `demos/usb_enum.md`).

## Usage

```bash
make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2   # or: fdrp2040 /media/$USER/RPI-RP2
lsusb -d 1209:0001
fido2-token -L
DEV="$(fido2-token -L | cut -d: -f1)"
fido2-token -I "$DEV"                         # GetInfo, options, pin retries
fido2-cred -M -i cred_param "$DEV" | fido2-cred -V -o cred
fido2-assert -G -i assert_param "$DEV" | fido2-assert -V pubkey es256
```

Hardware checklists live under `demos/`: `demos/milestone3_ctap2.md` covers
non-resident `fido2-cred` / `fido2-assert`, `demos/conformance.md` covers PIN,
resident credentials, and reset, and `demos/ctaphid_ping.sh` performs raw
CTAPHID INIT+PING.

Architecture, build, protocol support, and security details live in
[docs/architecture.md](docs/architecture.md),
[docs/building.md](docs/building.md),
[docs/ctap-support.md](docs/ctap-support.md), and
[docs/security-notes.md](docs/security-notes.md). See
[docs/user-guide.md](docs/user-guide.md) for step-by-step usage, browser
registration, backup-key guidance, and troubleshooting.

### Using as a backup key

This board can serve as a convenience or backup authenticator for sites that
allow multiple security keys, but it is not a certified security product:

- No Secure Element/OTP: the master key, PIN hash, and resident credentials
  live in the RP2040's external SPI flash and can be read or replaced with
  physical access.
- No secure boot or trusted attestation chain; packed self-attestation does not
  prove the device model.
- A lost, reset, or damaged board loses its resident Passkeys; keep at least one
  other authenticator or recovery method enrolled on important accounts.
- ClientPIN supports protocol 1 only, with at most 8 resident slots and
  truncated user metadata.

For personal use and secondary/backup authentication this is a useful and
reproducible setup; for high-value accounts pair it with a commercial
certified key or another recovery factor. See
[docs/security-notes.md](docs/security-notes.md) for the full threat model.

**Use at your own risk.** This project is provided "as is", without warranty or
guarantee of security, reliability, or fitness for a particular purpose. Do not
use it as the sole authentication factor for valuable accounts.

## Configuration

CMake cache variables:

- `FDRP2040_USB_VID` (default `0x1209`)
- `FDRP2040_USB_PID` (default `0x0001`)
- `FDRP2040_UP_GPIO` (default `-1` = BOOTSEL; a non-negative value selects a GPIO pin)
- `PICO_BOARD` (default `pico`)

## Project Layout

```
Makefile                 # root orchestrator
fdrp2040/                # component (firmware sources + host tests)
.make/                   # build/test/install/package scripts
CMakeLists.txt           # Pico SDK firmware target
bin/                     # UF2/ELF, flash helper, host tests
demos/                   # hardware check notes
docs/                    # architecture, build, protocol, and security guides
specs/                   # architectural specifications
third_party/             # local external deps (git-ignored): QCBOR, micro-ecc, Pico SDK
```

## Development

```bash
make setup             # fetch local dependencies (Catch2, QCBOR, micro-ecc, Pico SDK)
make build             # Pico SDK UF2/ELF + flash helper
make flash             # copy UF2 to UF2_MOUNT (see demos/usb_enum.md)
make test              # host Catch2 tests
make quality           # fmt, lint, test, firmware build
make check             # host syntax pass (portable sources)
make clean             # remove build and bin artifacts
```

Behavior and interfaces are driven by the numbered specifications under
`specs/` (`make quality` is the gate for every change).

## License

MIT — see [LICENSE](LICENSE).
