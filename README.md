# fdrp2040

FIDO2/CTAP2 authenticator firmware for the Raspberry Pi RP2040.

## Highlights

- FIDO2/CTAP2 and U2F/CTAP1 over USB HID on RP2040
- Pico SDK CMake build with a Make orchestrator
- Zero-heap firmware design with HID-only TinyUSB in production
- Host Catch2 tests and Debian packaging for the flash helper

## Prerequisites

- Raspberry Pi Pico SDK (`PICO_SDK_PATH`)
- Arm embedded toolchain (`arm-none-eabi-gcc`)
- CMake 3.13+
- Optional: `libfido2` tools (`fido2-token`), `clang-format`, `cppcheck`, `dpkg-deb`

## Installation

```bash
export PICO_SDK_PATH=/path/to/pico-sdk
make build
make install          # flash helper → ~/.local/bin/fdrp2040
# system-wide helper + UF2:
make package && sudo dpkg -i dist/fdrp2040_*.deb
```

Flash the UF2 to the board in BOOTSEL mode (see `demos/usb_enum.md`).

## Usage

```bash
make build
fdrp2040 /media/$USER/RPI-RP2    # copy UF2 to the BOOTSEL mount
lsusb -d 1209:0001
fido2-token -L                   # list device (GetInfo comes later)
```

## Configuration

CMake cache variables:

- `FDRP2040_USB_VID` (default `0x1209`)
- `FDRP2040_USB_PID` (default `0x0001`)
- `PICO_BOARD` (default `pico`)

## Project Layout

```
Makefile                 # root orchestrator
fdrp2040/                # component (firmware sources + host tests)
.make/                   # build/test/package scripts
CMakeLists.txt           # Pico SDK firmware target
bin/                     # UF2/ELF, flash helper, host tests
demos/                   # hardware check notes
specs/                   # architectural specifications
```

## Development

```bash
make setup             # download Catch2 header
make build             # Pico SDK UF2/ELF + flash helper
make test              # host Catch2 tests
make quality           # fmt, lint, test, firmware build
make check             # host syntax pass
make install           # install flash helper to ~/.local/bin
make uninstall         # remove flash helper
make package           # build .deb into dist/
make deb               # alias for package
make clean             # remove build/dist/bin artifacts
```

## License

MIT — see [LICENSE](LICENSE).
