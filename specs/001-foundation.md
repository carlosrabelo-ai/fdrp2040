# 001 — Foundation

- Status: `done`
- Depends on: `000`

## Goal

A contributor can clone the repository, run `make build`, flash `fdrp2040.uf2`, and see the board enumerate as a USB HID device named `fdrp2040 FIDO2 Key` with the configured VID/PID and board-derived serial.

## Invariants

From [000-constitution.md](000-constitution.md):

- English-only technical text; bilingual README stubs (`README.md` / `README-PT.md`) from the first commit.
- Pico SDK CMake target name `fdrp2040`; TinyUSB device HID-only in production `tusb_config.h`.
- Zero heap in `src/` production code.
- Product string exactly `fdrp2040 FIDO2 Key`; default VID/PID `0x1209`/`0x0001`; serial from `pico_get_unique_board_id_string`.
- HID Usage Page `0xF1D0`, Usage `0x01`, 64-byte IN/OUT reports.
- Workspace paths: `fdrp2040/src/main.c`, `fdrp2040/src/usb/tusb_config.h`, `fdrp2040/src/usb/usb_descriptors.c`, root `Makefile`, `.make/`, `LICENSE`, `specs/`.

## Behavior

### Bootstrap files

- Root `LICENSE` contains the project license text (OSI-approved; default MIT unless the first commit chooses another explicitly documented license).
- Root `README.md` stub includes: project name `fdrp2040`, one-line purpose (FIDO2/CTAP2 authenticator firmware for RP2040), and how to build (`make build` or equivalent Pico SDK CMake invocation).
- Root `README-PT.md` stub mirrors the same sections in Brazilian Portuguese.
- Root `.gitignore` ignores at least `build/`, `bin/`, common editor/OS files, and Pico SDK download/cache directories used by the build scripts.

### CMake firmware target

- Root `CMakeLists.txt` declares project/target `fdrp2040`, links Pico SDK, TinyUSB device, and produces `fdrp2040.elf` and `fdrp2040.uf2`.
- CMake options (or cache variables) expose `FDRP2040_USB_VID` (default `0x1209`) and `FDRP2040_USB_PID` (default `0x0001`).
- Board default is `pico` (RP2040).
- From the first firmware commit that introduces `CMakeLists.txt`, a minimal `src/main.c` must exist so `make build` can succeed; later tasks replace stubs with full USB behavior without leaving the tree unbuildable between tasks.

### TinyUSB configuration (`src/usb/tusb_config.h`)

- Device mode enabled; RHPORT 0.
- `CFG_TUD_HID` is `1`.
- `CFG_TUD_CDC` is `0` and `CFG_TUD_MSC` is `0` in production configuration.
- HID buffer sizes accommodate 64-byte reports.
- Endpoint 0 max packet size and MCU settings match RP2040 / Pico SDK TinyUSB port expectations.

### USB descriptors (`src/usb/usb_descriptors.c` / `.h`)

- Device descriptor uses the configured VID/PID.
- Configuration includes one HID interface with an interrupt IN and interrupt OUT endpoint, each with `wMaxPacketSize` 64.
- HID report descriptor encodes Usage Page `0xF1D0`, Usage `0x01`, and one Input report plus one Output report of 64 bytes (8-bit × 64).
- String descriptor index for product returns exactly `fdrp2040 FIDO2 Key`.
- String descriptor index for serial is filled from `pico_get_unique_board_id_string` into a static buffer large enough for the SDK helper output (including NUL).

### Main entry (`src/main.c`)

- Initializes stdio optionally for debug builds only; production path must not require a CDC interface.
- Calls `tusb_init()` (or Pico SDK equivalent board USB init + TinyUSB init).
- Enters a forever loop calling `tud_task()` (and later CTAPHID service hooks added in `003`).
- On HID mount, the device is ready to accept OUT reports (handlers may be stubs until `003` wires CTAPHID).

### Makefile orchestration

- `make build` configures (if needed) and builds the firmware via `.make/build.sh`, leaving artifacts under `build/` (and optionally copying UF2/ELF to `bin/`).
- `make clean` removes the build tree.
- `make help` lists contributor targets.

### Enumeration demo

- `demos/usb_enum.md` documents how to flash the UF2 and confirm enumeration with `lsusb` (VID:PID `1209:0001` by default) and/or `fido2-token -L`, expecting product string `fdrp2040 FIDO2 Key`.

## Acceptance

- Bootstrap files exist: `LICENSE`, `README.md`, `README-PT.md`.
- Human checkpoint (build): `make build` completes successfully and produces `build/fdrp2040.uf2` (or documented path) and the corresponding ELF.
- Human checkpoint (hardware): after flashing the UF2 per `demos/usb_enum.md`, the host OS enumerates a HID device whose product string is `fdrp2040 FIDO2 Key` and whose VID/PID match the configured defaults (`1209:0001` unless overridden). Serial string is non-empty board-unique hex from the SDK helper. `fido2-token -L` lists the device when libfido2 is installed.
- Until `002`, there is no requirement that `make test` exist; build + enumeration are the gates for this spec’s tasks.
- CTAPHID INIT/PING and `fido2-token -I` are **not** required here (`003` / `005`).

## Out of scope

- Host unit-test harness and `make quality` (`002`).
- CTAPHID state machine and INIT/PING (`003`).
- Flash KV, user presence, crypto HAL (`004`).
- CTAP2 CBOR commands (`005`, `006`).
- Full README narrative and `docs/` (`007`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [x] 001.1 License — add root `LICENSE` (default MIT unless otherwise chosen); locked by file presence.
- [x] 001.2 README stubs — add root `README.md` and `README-PT.md` stubs (name, purpose, build pointer); locked by stub content review.
- [x] 001.3 Gitignore — add root `.gitignore` covering `build/`, `bin/`, editor/OS, and Pico SDK cache paths; locked by path review.
- [x] 001.4 Makefile skeleton — add root `Makefile` with `help`/`build`/`clean` and `.make/build.sh` that fails clearly if Pico SDK is unset; locked by `make help` and `make clean`.
- [x] 001.5 CMake target and stub main — add root `CMakeLists.txt` (VID/PID defaults `0x1209`/`0x0001`) and a minimal `src/main.c` so the firmware target links; locked by `make build` producing UF2/ELF.
- [x] 001.6 TinyUSB HID-only config — add `src/usb/tusb_config.h` with HID enabled and CDC/MSC disabled; locked by `make build`.
- [x] 001.7 USB descriptors — implement `src/usb/usb_descriptors.c` / `.h` with FIDO HID report descriptor, product string `fdrp2040 FIDO2 Key`, and serial from `pico_get_unique_board_id_string`; locked by `make build`.
- [x] 001.8 USB main loop — flesh out `src/main.c` to init TinyUSB and run `tud_task` forever with descriptors registered; locked by `make build` and hardware enumeration per `demos/usb_enum.md`.
- [x] 001.9 Enumeration demo — add `demos/usb_enum.md` with flash + `lsusb` / `fido2-token -L` steps; locked by file presence matching Acceptance.
