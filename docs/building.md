# Building

## Prerequisites

- Raspberry Pi Pico SDK with MbedTLS and TinyUSB submodules (`PICO_SDK_PATH`),
  or let `make setup` fetch a local copy (see below)
- Arm GNU Toolchain (`arm-none-eabi-gcc`, newlib, `libstdc++-arm-none-eabi-newlib`)
- CMake 3.13+
- Optional: `libfido2` tools (`fido2-token`, `fido2-cred`, `fido2-assert`),
  `clang-format`, `cppcheck`

## Local dependencies (`make setup`)

The repository does not commit third-party sources. `make setup` populates
project-local, git-ignored paths:

| Path | Pinned source |
| --- | --- |
| `third_party/qcbor/` | QCBOR `v1.7.1` |
| `third_party/micro-ecc/` | micro-ecc commit `13d27b5c093ff99246b87bad0b4e496afcd5fa41` |
| `third_party/pico-sdk/` | Pico SDK `2.1.1` with submodules (TinyUSB, MbedTLS) |
| `fdrp2040/lib/catch.hpp` | Catch2 `v2.13.10` single header |
| `pico_sdk_import.cmake` | copied from the local Pico SDK |

`make setup` is idempotent. You can override the fetched refs with
`QCBOR_TAG`, `MICRO_ECC_COMMIT`, or `PICO_SDK_TAG`. If `PICO_SDK_PATH` is
already set to a valid SDK, setup reuses it and skips the local clone.

## Build and flash

```bash
make setup
make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2
```

`make build` configures an out-of-tree CMake build in `build/` and produces
`build/fdrp2040.elf` and `build/fdrp2040.uf2`. Copies are placed in `bin/`,
which also receives the flash helper script `bin/fdrp2040`.

To flash manually, hold BOOTSEL while connecting USB, then copy the UF2:

```bash
cp bin/fdrp2040.uf2 /media/$USER/RPI-RP2/
```

The board reboots automatically. Verify enumeration with `lsusb -d
1209:0001` and `fido2-token -L`; `fido2-token -I <dev>` should report
`caps: 0x05`, version `FIDO_2_0`, and a 16-byte AAGUID.

## Make targets

| Target | Purpose |
| --- | --- |
| `make setup` | Fetch local dependencies |
| `make build` | Configure and build firmware (`CMAKE_BUILD_TYPE=Release`) |
| `make flash` | Copy UF2 to `UF2_MOUNT` (or run the local helper) |
| `make run` | Execute the flash helper with optional mount path |
| `make test` | Compile and run host Catch2 tests |
| `make check` | Host syntax pass over portable firmware sources |
| `make lint` | Run `cppcheck` when installed (fails on findings) |
| `make fmt` | Format sources with `clang-format` when installed |
| `make quality` | `fmt` → `lint` → `test` → firmware build |
| `make clean` | Remove `build/` and `bin/` artifacts |

No system-wide binary installer or `.deb` package is provided; build, flash,
and run from the checkout.

## udev rule

On Linux, non-root access to the HID device (`fido2-token`, browsers, and other
FIDO2 clients) requires a udev rule for VID:PID `1209:0001`. Create it manually:

```bash
sudo tee /etc/udev/rules.d/70-fdrp2040.rules >/dev/null <<'EOF'
KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="0001", MODE="0660", GROUP="plugdev", TAG+="uaccess"
EOF
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=hidraw
```

The rule grants access through the `plugdev` group and `uaccess` ACLs. Then
unplug/replug the board and restart the browser. If your session does not use
`uaccess` ACLs, add your user to the `plugdev` group and log out/in:

```bash
sudo usermod -aG plugdev "$USER"
```

Check the resulting permissions with `ls -l /dev/hidraw*` or:

```bash
udevadm info --query=property --name=/dev/hidrawN | grep -E 'TAGS|DEVPATH'
```

Rules can also be placed in `/run/udev/rules.d` or `/usr/lib/udev/rules.d`;
Debian reads `/etc/udev/rules.d` first, so a file there overrides rules with
the same name in the other directories.

## CMake configuration

The firmware target is declared in the root `CMakeLists.txt`. Useful cache
variables:

| Variable | Default | Meaning |
| --- | --- | --- |
| `FDRP2040_USB_VID` | `0x1209` | USB vendor ID |
| `FDRP2040_USB_PID` | `0x0001` | USB product ID |
| `FDRP2040_UP_GPIO` | `-1` | User-presence GPIO (`-1` = BOOTSEL) |
| `PICO_BOARD` | `pico` | Pico SDK board definition |
| `CMAKE_BUILD_TYPE` | `Release` | CMake build type |

To change a cache variable from the command line, configure once and then
build (the values persist in `build/CMakeCache.txt`):

```bash
cmake -S . -B build \
  -DPICO_SDK_PATH="$PICO_SDK_PATH" \
  -DFDRP2040_USB_VID=0x1209 \
  -DFDRP2040_USB_PID=0x0002 \
  -DFDRP2040_UP_GPIO=15 \
  -DPICO_BOARD=pico
make build
```

The Pico SDK may build `picotool` from source on first configure if no
compatible system `picotool` is installed; this warning does not affect the
firmware target. CDC and MSC are disabled in the production TinyUSB
configuration; do not enable them for this firmware.

## Host tests and quality

`make test` compiles the portable firmware modules plus the MbedTLS sources
from the local Pico SDK and runs Catch2 into `bin/fdrp2040-tests`. It does not
require USB hardware or `fido2-token`. `make quality` runs formatting and lint
when the tools are installed, then tests and the release firmware build.
