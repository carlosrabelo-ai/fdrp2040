# fdrp2040

FIDO2/CTAP2 authenticator firmware for the Raspberry Pi RP2040.

## Highlights

- FIDO2/CTAP2 over USB HID on RP2040 with CTAPHID framing (INIT, PING, WINK, CANCEL, keep-alive)
- `authenticatorGetInfo`, non-resident and resident `MakeCredential`, `GetAssertion`, and `GetNextAssertion` over `CTAPHID_CBOR`
- ClientPIN protocol 1 (`getRetries`, `getKeyAgreement`, `setPIN`, `changePIN`, `getPINToken`) with `pinUvAuthParam` enforcement
- Resident Passkeys in flash slots with encrypted private seeds, plus `authenticatorReset` in the 10-second boot window
- Deterministic non-resident credential derivation with packed self-attestation (ECDSA P-256)
- Zero-heap firmware design with HID-only TinyUSB in production
- Pico SDK CMake build with a Make orchestrator, host Catch2 tests, and Debian packaging for the flash helper

## Prerequisites

- Raspberry Pi Pico SDK (`PICO_SDK_PATH`), or let `make setup` fetch all local third-party dependencies (Pico SDK, QCBOR, micro-ecc, Catch2) into git-ignored paths
- Arm embedded toolchain (`arm-none-eabi-gcc`)
- CMake 3.13+
- Optional: `libfido2` tools (`fido2-token`, `fido2-cred`, `fido2-assert`), `clang-format`, `cppcheck`, `dpkg-deb`

## Installation

```bash
make setup            # download/fetch local dependencies (all git-ignored)
make build            # or export PICO_SDK_PATH=/path/to/pico-sdk first
make flash UF2_MOUNT=/media/$USER/RPI-RP2   # with the board in BOOTSEL mode
make install          # flash helper → ~/.local/bin/fdrp2040; UF2 → ~/.local/share/fdrp2040
# system-wide helper + UF2:
make package && sudo dpkg -i dist/fdrp2040_*.deb
```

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
[docs/security-notes.md](docs/security-notes.md).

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
make install           # install flash helper + UF2 under ~/.local
make uninstall         # remove installed flash helper + UF2
make package           # build .deb into dist/
make deb               # alias for package
make clean             # remove build/dist/bin artifacts
```

Behavior and interfaces are driven by the numbered specifications under
`specs/` (`make quality` is the gate for every change).

## License

MIT — see [LICENSE](LICENSE).
