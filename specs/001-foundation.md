# 001 — Foundation

- Status: `specified`
- Depends on: `000`

## Goal

A contributor can run `make build`, flash `fdrp2040.uf2`, and see the board enumerate as a USB HID device named `fdrp2040 FIDO2 Key` with the configured VID/PID and a board-derived serial string.

## Invariants

From [000-constitution.md](000-constitution.md):

- English-only technical text; bilingual README stubs (`README.md` / `README-PT.md`) and `LICENSE` exist from the first commit.
- Project configuration overrides: `install: false`, `package: false`, `install_system: false`, `windows: false`; no installer or package targets.
- Pico SDK CMake target name is `fdrp2040`; firmware sources live under `fdrp2040/src/`; Makefile is a thin CMake facade.
- TinyUSB device is HID-only in production: `CFG_TUD_HID = 1`, `CFG_TUD_CDC = 0`, `CFG_TUD_MSC = 0`.
- Product string is exactly `fdrp2040 FIDO2 Key`; default VID/PID are `0x1209` / `0x0001`; serial comes from `pico_get_unique_board_id_string`.
- HID Usage Page `0xF1D0`, Usage `0x01`, 64-byte IN/OUT reports, no report IDs.
- Workspace paths: `Makefile`, `fdrp2040/Makefile`, `.make/build.sh`, `.make/pico_sdk.sh`, `CMakeLists.txt`, `pico_sdk_import.cmake`, `LICENSE`, `README*.md`, `.gitignore`, `bin/.gitkeep`, `fdrp2040/src/main.c`, `fdrp2040/src/usb/*`.

## Behavior

### Bootstrap files

- Root `LICENSE` contains the MIT license text with copyright line `Copyright (c) 2026 fdrp2040 contributors` and the standard “AS IS” warranty disclaimer.
- Root `README.md` stub contains the project name `fdrp2040`, a one-line purpose (FIDO2/CTAP2 authenticator firmware for the Raspberry Pi RP2040), and build/flash pointers (`make setup`, `make build`, `make flash` or UF2 copy).
- Root `README-PT.md` mirrors the same stub sections in Brazilian Portuguese.
- Root `.gitignore` uses uppercase banner sections in order: `SECRETS`, `CPP`, `EDITORS`, `OS` (no AI/agent tooling section, no `dist/`):
  - `SECRETS` files: `.env`, `.env.*`, `!.env.example`, `*.key`, `*.pem`, `credentials.json`.
  - `CPP` directories: `bin/*` with `!bin/.gitkeep`, `build/`, `obj/`, `pico-sdk/`, `.pico-sdk/`, `third_party/micro-ecc/`, `third_party/qcbor/`; files: `*.a`, `*.d`, `*.o`, `*.out`, `*.so`, `*.elf`, `*.uf2`, `*.hex`, `*.bin`, `*.dis`, `*.map`, `compile_commands.json`, `CMakeCache.txt`, `CMakeFiles/`, `cmake_install.cmake`, `Makefile.bak`, `fdrp2040/lib/catch.hpp`, `pico_sdk_import.cmake`.
  - `EDITORS`: `.vscode/`, `.idea/`, `*.swp`, `*.swo`, `*~`.
  - `OS`: `.DS_Store`, `Thumbs.db`.
- Tracked `bin/.gitkeep` keeps the artifacts directory in the tree; source files under `fdrp2040/src/` are never ignored (`git check-ignore -v fdrp2040/src/main.c` prints nothing).

### Makefile and CMake bootstrap

- Root `Makefile` and `fdrp2040/Makefile` start with `MAKEFLAGS += --no-print-directory`, blank line, `.DEFAULT_GOAL := help`; root delegates targets with `$(MAKE) -C fdrp2040`.
- Component `help` uses `grep -hE '^[a-zA-Z_-]+:.*## ' $(MAKEFILE_LIST) | sort | awk 'BEGIN {FS = ":.*## "} {printf "  %-15s %s\n", $$1, $$2}'`.
- Foundation targets are `help` and `build`; `.make/pico_sdk.sh` resolves `PICO_SDK_PATH` from the environment or local candidate paths (`third_party/pico-sdk`, `pico-sdk/`, `.pico-sdk/`) and fails with a `make setup` hint if missing; `.make/build.sh` configures CMake with `CMAKE_BUILD_TYPE=Release` (overridable), `PICO_BOARD=pico`, and `PICO_SDK_PATH`, then builds and copies `fdrp2040.uf2`/`.elf` to `bin/`; `make clean` is added in `002`.
- Root `CMakeLists.txt` requires CMake 3.13, includes `pico_sdk_import.cmake`, declares `project(fdrp2040 C CXX ASM)`, sets C11/C++17, initializes the Pico SDK, and defines cache variables:
  - `PICO_BOARD` default `pico`
  - `FDRP2040_USB_VID` default `0x1209`
  - `FDRP2040_USB_PID` default `0x0001`
  - `FDRP2040_UP_GPIO` default `-1` (BOOTSEL; non-negative selects active-low GPIO)
- Firmware target `fdrp2040` links `pico_stdlib`, `pico_unique_id`, `pico_rand`, `hardware_flash`, `pico_mbedtls`, and `tinyusb_device`; defines `FDRP2040_USB_VID`, `FDRP2040_USB_PID`, and `FDRP2040_UP_GPIO`; disables USB/UART stdio (`pico_enable_stdio_usb(fdrp2040 0)`, `pico_enable_stdio_uart(fdrp2040 0)`) and adds extra outputs (`pico_add_extra_outputs(fdrp2040)`), producing `build/fdrp2040.elf` and `build/fdrp2040.uf2`.
- `pico_sdk_import.cmake` is the local ignored copy of the Pico SDK import script (env/cache support for `PICO_SDK_PATH`, `PICO_SDK_FETCH_FROM_GIT`, `PICO_SDK_FETCH_FROM_GIT_PATH`, `PICO_SDK_FETCH_FROM_GIT_TAG`); it must exist for a build and is refreshed by `make setup` in `002`.

### TinyUSB configuration (`src/usb/tusb_config.h`)

- Defaults: `BOARD_TUD_RHPORT 0`, `BOARD_TUD_MAX_SPEED OPT_MODE_DEFAULT_SPEED`, `CFG_TUSB_OS OPT_OS_NONE`, `CFG_TUSB_DEBUG 0`, `CFG_TUSB_MEM_SECTION` empty, `CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))`, `CFG_TUD_ENDPOINT0_SIZE 64`.
- Device classes forced: `CFG_TUD_ENABLED = 1`, `CFG_TUD_HID = 1`, `CFG_TUD_CDC = 0`, `CFG_TUD_MSC = 0`, `CFG_TUD_MIDI = 0`, `CFG_TUD_VENDOR = 0`; `CFG_TUD_HID_EP_BUFSIZE = 64`. `CFG_TUSB_MCU` must be defined or `#error`.
- `src/usb/tusb_config_check.c` forces `CFG_TUSB_MCU = OPT_MCU_RP2040`, includes the header, and fails compilation if `CFG_TUD_ENABLED != 1`, `BOARD_TUD_RHPORT != 0`, `CFG_TUD_HID != 1`, `CFG_TUD_CDC != 0`, `CFG_TUD_MSC != 0`, or `CFG_TUD_HID_EP_BUFSIZE < 64`; it exports `const int fdrp2040_tusb_hid_only`.

### USB descriptors (`src/usb/usb_descriptors.c` and `src/usb/usb_descriptors.h`)

- Header macros: `FDRP2040_USB_VID` default `0x1209`, `FDRP2040_USB_PID` default `0x0001`, `FDRP2040_USB_PRODUCT_STRING` exact `"fdrp2040 FIDO2 Key"`.
- One HID interface, endpoints `EPNUM_HID_OUT = 0x01` and `EPNUM_HID_IN = 0x81`; config descriptor uses `TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_TOTAL_LEN, 0x00, 100)` and `TUD_HID_INOUT_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report), 0x01, 0x81, 64, 5)`.
- Device descriptor: `bcdUSB 0x0200`, class/subclass/protocol `0x00`, `bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE`, configured VID/PID, `bcdDevice 0x0100`, manufacturer/product/serial string indices 1/2/3, one configuration.
- HID report descriptor is 34 bytes encoding Usage Page `0xF1D0`, Usage `0x01`, Application collection, Input report usage `0x20` (64 × 8-bit data/var/abs), Output report usage `0x21` (64 × 8-bit data/var/abs), End Collection; no report IDs.
- Strings table: index 0 English (`0x0409`), index 1 `"fdrp2040"`, index 2 `"fdrp2040 FIDO2 Key"`, index 3 runtime serial from `pico_get_unique_board_id_string` in `usb_serial` sized `PICO_UNIQUE_BOARD_ID_SIZE_BYTES * 2 + 1`; UTF-16 conversion uses `desc_str[33]` (max 32 characters), header `(TUSB_DESC_STRING << 8) | (2 * count + 2)`, ignores `langid`, returns `NULL` for out-of-range index.
- TinyUSB callbacks: `tud_descriptor_device_cb`, `tud_descriptor_configuration_cb`, `tud_hid_descriptor_report_cb`, `tud_descriptor_string_cb`, `tud_hid_get_report_cb` (returns 0), and `tud_hid_set_report_cb` accepting only `HID_REPORT_TYPE_OUTPUT`, non-NULL buffer, and `bufsize >= 64`; HID OUT delivery to CTAPHID is wired in `003`.

### Main entry (`src/main.c`)

- Foundation `main` calls `tusb_init` with a device-only `tusb_rhport_init_t { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO }` on `BOARD_TUD_RHPORT`, then loops calling `tud_task()` forever.
- No CDC or UART stdio path is initialized; production USB remains HID-only.
- Later specs extend startup with user presence, self-test, provisioning, ClientPIN state, CTAPHID callbacks, and the TX queue.

### Enumeration demo (`demos/usb_enum.md`)

- Documents flashing with `make flash UF2_MOUNT=/media/$USER/RPI-RP2`, `make run -- /media/$USER/RPI-RP2`, or manual `cp bin/fdrp2040.uf2 /media/$USER/RPI-RP2/`; without a mount path `make flash` prints usage and exits 0.
- Checks `lsusb | grep -i 1209`, expects VID:PID `1209:0001` (or configured override), product string `fdrp2040 FIDO2 Key`, non-empty serial, and `fido2-token -L` listing; it does not require `fido2-token -I` before GetInfo exists in `005`.

## Acceptance

- Bootstrap checklist: `LICENSE`, `README.md`, `README-PT.md`, `.gitignore`, `bin/.gitkeep` exist; `.gitignore` contains the four bannered sections and ignores `build/`, `bin/*`, `third_party` checkouts, `pico_sdk_import.cmake`, Catch2 header, editor/OS noise; source files are not ignored.
- Host/command checkpoint: `make help` lists foundation targets; `make build` exits 0 and produces `build/fdrp2040.uf2`, `build/fdrp2040.elf`, and copies in `bin/`.
- Hardware checkpoint: after flashing per `demos/usb_enum.md`, `lsusb -d 1209:0001` shows `fdrp2040 FIDO2 Key` with a board-unique non-empty serial and `fido2-token -L` lists the device.
- CTAPHID INIT/PING (`003`), `fido2-token -I` (`005`), and host test infrastructure (`002`) are not required by this spec.

## Out of scope

- Host test harness, dependency setup, and `make quality` (`002`).
- CTAPHID framing, channel state machine, INIT/PING/CANCEL/WINK/keep-alive (`003`).
- Flash KV, user presence, boot self-test, and crypto HAL (`004`).
- CTAP2 provisioning, GetInfo, MakeCredential, GetAssertion, ClientPIN, resident keys, and Reset (`005`, `006`, `007`).
- Full README narrative and `docs/` guides (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 001.1 License — add root `LICENSE` with MIT text and `Copyright (c) 2026 fdrp2040 contributors`; locked by file content review.
- [ ] 001.2 English README stub — add `README.md` with project name, one-line purpose, and build/flash pointers; locked by stub section review.
- [ ] 001.3 Portuguese README stub — add `README-PT.md` mirroring the English stub sections; locked by bilingual section parity review.
- [ ] 001.4 Workspace layout and `.gitignore` — add `bin/.gitkeep`, source/test directories, and bannered `.gitignore` rules (no `dist/`); locked by `git check-ignore -v` showing source paths are not ignored and build outputs are ignored.
- [ ] 001.5 Makefile bootstrap and firmware build — add root/component Makefiles with opening lines and `help`/`build` targets, `.make/pico_sdk.sh`, and `.make/build.sh` producing UF2/ELF; locked by `make help` and `make build`.
- [ ] 001.6 CMake target and minimal main — add root `CMakeLists.txt`, local `pico_sdk_import.cmake`, and minimal `src/main.c` producing UF2/ELF with VID/PID defaults; locked by `make build`.
- [ ] 001.7 TinyUSB HID-only config — add `src/usb/tusb_config.h` and `src/usb/tusb_config_check.c` enforcing HID-only device mode and 64-byte buffers; locked by `make build`.
- [ ] 001.8 USB descriptors — implement `src/usb/usb_descriptors.c` and `src/usb/usb_descriptors.h` with FIDO HID report descriptor, configured VID/PID, product/manufacturer strings, runtime board serial, and TinyUSB callbacks; locked by `make build`.
- [ ] 001.9 USB main loop — flesh out `src/main.c` to initialize device-only TinyUSB and run `tud_task` forever; locked by `make build` and hardware enumeration per `demos/usb_enum.md`.
- [ ] 001.10 Enumeration demo — add `demos/usb_enum.md` with flash commands, `lsusb` checks, product/serial expectations, and `fido2-token -L` check; locked by file content matching Acceptance.
