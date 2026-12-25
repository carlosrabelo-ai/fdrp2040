# 002 — Test infrastructure

- Status: `specified`
- Depends on: `001`

## Goal

A contributor can run `make setup`, `make test`, and `make quality` to fetch local dependencies, execute the host Catch2 suite, and gate a Release firmware build without attached RP2040 hardware.

## Invariants

From [000-constitution.md](000-constitution.md):

- `Makefile` / `.make/` are the contributor entry point; root delegates one-line recipes to `fdrp2040/Makefile`, which delegates to `../.make/*.sh`.
- Host tests live under `fdrp2040/tests/` and compile with desktop `gcc`/`g++` (C11 protocol units, C++20 Catch2 harness); host tests may use host libc.
- Firmware remains heap-free; host-only fakes replace Pico-only flash and user-presence modules.
- `make quality` runs formatting, linting, tests, and Release firmware build; it never requires USB hardware or `fido2-token`.
- Project configuration overrides: `install: false`, `package: false`, `install_system: false`, `windows: false`; Makefiles contain no installer, package, or alias targets.
- Third-party sources are project-local, git-ignored checkouts populated only by `make setup`; `third_party/README.md` stays tracked.

## Behavior

### Make targets

Root and component Makefiles have identical `.PHONY` sorted alphabetically: `build check clean flash fmt help lint quality run setup test`. Root `help` delegates to `$(MAKE) -C fdrp2040 help`. Component `help` lists every target with a `##` description using grep+awk.

| Target | Behavior |
| --- | --- |
| `make help` | Print all public targets with descriptions |
| `make setup` | Download/fetch pinned local dependencies into ignored paths and refresh `pico_sdk_import.cmake` |
| `make build` | Configure and build Release firmware via `.make/build.sh`, copy UF2/ELF to `bin/`, generate local flash helper `bin/fdrp2040` |
| `make run` | Execute local `bin/fdrp2040` helper with optional args via `.make/run.sh` |
| `make flash` | Copy `bin/fdrp2040.uf2` to `UF2_MOUNT` using local helper when present; print usage and exit 0 when no mount is given |
| `make test` | Compile and run host Catch2 suite via `.make/test.sh`; exit 0 iff all tests pass |
| `make check` | Host syntax pass over portable sources via `.make/check.sh` |
| `make lint` | Run `cppcheck` when installed via `.make/lint.sh`; fail on findings |
| `make fmt` | Run `clang-format -i` when installed via `.make/fmt.sh` |
| `make quality` | Run `.make/quality.sh`: fmt → lint → test → build |
| `make clean` | Remove `build/`, `bin/host-obj/`, helper, UF2/ELF, and test binary while keeping `bin/.gitkeep` |

No `install`, `uninstall`, `package`, `deb`, or `install-system` targets exist; `dist/` is neither generated nor ignored.

### Dependency setup (`setup.sh`)

- Script starts with `#!/usr/bin/env bash` and `set -euo pipefail`.
- Env overrides: `QCBOR_TAG` default `v1.7.1`; `MICRO_ECC_COMMIT` default `13d27b5c093ff99246b87bad0b4e496afcd5fa41`; `PICO_SDK_TAG` default `2.1.1`; `PICO_SDK_PATH` reuses an existing valid SDK if set.
- Downloads with `curl -fsSL`, falling back to `wget -qO`, else prints an error: Catch2 `v2.13.10` `catch.hpp` to `fdrp2040/lib/catch.hpp`, QCBOR tag tarball extracted to `third_party/qcbor`, micro-ecc commit tarball extracted to `third_party/micro-ecc`, and Pico SDK `2.1.1` git clone with `--recurse-submodules --shallow-submodules` to `third_party/pico-sdk` (unless reusing `PICO_SDK_PATH`).
- Setup is idempotent and skips each download/clone when its marker exists (`catch.hpp`, `qcbor_decode.c`, `uECC.c`, `pico_sdk_init.cmake`). It copies `$SDK_PATH/external/pico_sdk_import.cmake` to repository root `pico_sdk_import.cmake`; warns if missing.
- Tracked `third_party/README.md` documents ignored directories (`micro-ecc/`, `qcbor/`, `pico-sdk/`), pinned refs/purposes, and local-only `fdrp2040/lib/catch.hpp` and `pico_sdk_import.cmake`.

### Pico SDK resolution and firmware build scripts

- `.make/pico_sdk.sh` defines `resolve_pico_sdk_path <repo_root>`: uses `$PICO_SDK_PATH` if set; otherwise searches `<repo>/third_party/pico-sdk`, `<repo>/pico-sdk`, `<repo>/.pico-sdk` for `pico_sdk_init.cmake`; validates `lib/mbedtls`; prints `Using Pico SDK: <path>`; on failure prints `error: Pico SDK not found`/missing submodule hint with `make setup` and returns non-zero.
- `.make/build.sh` env defaults: `BUILD_DIR=<repo>/build`, `BINARY_NAME=fdrp2040`, `PICO_BOARD=pico`, `CMAKE_BUILD_TYPE=Release`. It requires local QCBOR, micro-ecc, `pico_sdk_import.cmake`, and `CMakeLists.txt`, runs `cmake -S <repo> -B <build> -DPICO_BOARD=... -DCMAKE_BUILD_TYPE=... -DPICO_SDK_PATH=...` and `cmake --build <build> --parallel`, then copies `fdrp2040.uf2`/`.elf` to `bin/`.
- After build, `build.sh` generates executable `bin/fdrp2040`: it locates sibling `bin/fdrp2040.uf2`; with one argument it validates a directory and copies the UF2 there; with no argument prints usage/example and exits 0; missing UF2 or non-directory argument prints an error and exits non-zero.
- `.make/run.sh` verifies executable `bin/fdrp2040` exists (otherwise prints `Binary not found. Run 'make build' first.`) and `exec`s it with args.
- `.make/flash.sh` locates `bin/fdrp2040.uf2` and helper; missing UF2 prints an error and `make build` hint; no mount prints usage (`make flash UF2_MOUNT=...`, `make run -- ...`, UF2 path) and exits 0; a non-directory mount errors; otherwise executes the helper with the mount or copies the UF2 and reports the copy.
- `.make/clean.sh` removes `build/`, `bin/host-obj/`, `bin/fdrp2040`, `bin/fdrp2040.uf2`, `bin/fdrp2040.elf`, `bin/fdrp2040-tests` and leaves `bin/.gitkeep`.

### Host test harness

- `fdrp2040/tests/test_main.cpp` defines `CATCH_CONFIG_MAIN` and includes `catch.hpp`.
- `.make/test.sh` compiles every sorted `fdrp2040/tests/*.cpp` (including `test_main.cpp`) with `g++ -std=c++20 -Wall -Wextra -Wpedantic -I fdrp2040/lib -I fdrp2040/src`, and runs the result as `bin/fdrp2040-tests` forwarding args. If `fdrp2040/lib/catch.hpp` is missing it invokes `.make/setup.sh`; if no test `.cpp` files exist it errors.
- Host C sources compile with `gcc -std=c11 -Wall -Wextra -Wpedantic -I fdrp2040/src` to `bin/host-obj/<basename>.o`; the final harness covers `src/ctaphid/*.c`, `src/flash/crc32.c` (not `flash_kv.c`), `src/crypto/crypto_hal.c`, `src/ctap2/*.c`, `src/cred/*.c`, plus `tests/flash_kv_fake.c` and `tests/user_presence_fake.c` as those files land in later specs. The initial `HOST_C_SRCS` list contains only files that exist at the time; each later feature task that adds a host-portable source, fake, or test double extends `.make/test.sh`'s source list so `make test` stays green after every task.
- Host harness links MbedTLS sources from `$PICO_SDK_PATH/lib/mbedtls/library` (`aes.c`, `sha256.c`, `md.c`, `platform_util.c`, `platform.c`) with `-I.../include` and `-DMBEDTLS_CONFIG_FILE="crypto/mbedtls_config_host.h"`; links `third_party/micro-ecc/uECC.c` with `-I third_party/micro-ecc`, `uECC_OPTIMIZATION_LEVEL=2`, only `uECC_SUPPORTS_secp256r1=1`, other curves `0`, `uECC_SUPPORT_COMPRESSED_POINT=0`; links QCBOR `UsefulBuf.c`, `qcbor_encode.c`, `qcbor_decode.c`, `qcbor_err_to_str.c`, `ieee754.c` with fixed-buffer/no-float/indefinite flags. Extra micro-ecc flags apply to `/micro-ecc/`, `/crypto/crypto_hal.c`, and `/cred/`; QCBOR flags apply to `/qcbor/` and `/ctap2/`.
- Initial smoke case is Catch2 `TEST_CASE("harness smoke", "[smoke]")` in `fdrp2040/tests/test_harness_smoke.cpp` asserting `1 + 1 == 2`; later specs add their test translation units and host fakes.

### Quality, check, lint, and format scripts

- `.make/quality.sh` runs four steps in order, aborting on first failure and printing `quality: <label>`; successful finish prints `quality: ok`. Steps: `fmt.sh`, `lint.sh`, `test.sh`, `build.sh`.
- `.make/fmt.sh`: if `clang-format` absent prints skip and exits 0; otherwise runs `clang-format -i` on `*.c`, `*.h`, `*.cpp`, `*.hpp` under `fdrp2040/src` and `fdrp2040/tests`.
- `.make/lint.sh`: if `cppcheck` absent prints skip and exits 0; otherwise runs `cppcheck --enable=warning,style,performance --std=c11 --error-exitcode=1 --suppress=missingIncludeSystem` over `fdrp2040/src` with include paths and QCBOR/micro-ecc compile definitions; findings fail.
- `.make/check.sh`: finds all `*.c`/`*.cpp` under `fdrp2040/src` sorted; errors if none; runs `gcc -std=c11 -Wall -Wextra -Wpedantic -fsyntax-only` with source/QCBOR includes and QCBOR flags; skips firmware-only `main.c`, `usb/*`, `board/user_presence.c`, `flash/flash_kv.c`, and `crypto/crypto_hal.c`, prints skipped list and portable count, and fails if no portable source was checked.

## Acceptance

- `bash -n .make/*.sh` passes; `make help` lists only the ten targets above with no install/package/deb targets.
- `make setup` produces `fdrp2040/lib/catch.hpp`, `third_party/qcbor`, `third_party/micro-ecc`, `third_party/pico-sdk`, and `pico_sdk_import.cmake`; rerunning is idempotent.
- `make test` compiles and runs `bin/fdrp2040-tests`, including `harness smoke` in `fdrp2040/tests/test_harness_smoke.cpp`, with exit 0.
- `make check`, `make lint`, and `make fmt` exit 0 when tools are missing or clean; `make lint` fails when cppcheck reports findings.
- `make quality` exits 0 on a clean checkout with local dependencies and Pico SDK present, without USB hardware or `fido2-token`.
- `make build` creates `bin/fdrp2040.uf2`, `bin/fdrp2040.elf`, and executable `bin/fdrp2040`; `bin/fdrp2040` prints usage/exit 0 without args and copies UF2 with a valid directory argument; `make flash` without `UF2_MOUNT` prints usage and exits 0; `make clean` leaves `bin/.gitkeep` only.
- Tracked `third_party/README.md` matches the ignored dependency table (QCBOR `v1.7.1`, micro-ecc commit `13d27b5c093ff99246b87bad0b4e496afcd5fa41`, Pico SDK `2.1.1`, Catch2 `v2.13.10`, copied `pico_sdk_import.cmake`).

## Out of scope

- CTAPHID protocol tests and transport implementation (`003`).
- Flash/crypto/board host tests and firmware modules (`004`).
- CTAP2 CBOR, provisioning, credential, and GetInfo tests (`005`).
- ClientPIN, resident keys, and Reset tests (`006`, `007`).
- Full public documentation and `docs/` guides (`008`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked.

- [ ] 002.1 Local dependency setup — add `.make/setup.sh` downloading pinned Catch2, QCBOR, micro-ecc, and Pico SDK (or reusing `PICO_SDK_PATH`) and copying `pico_sdk_import.cmake`; locked by `make setup` path checks and idempotence.
- [ ] 002.2 Dependency README — add tracked `third_party/README.md` describing ignored dependency paths, pinned refs, and local-only files; locked by content review.
- [ ] 002.3 Host Catch2 runner — add `fdrp2040/tests/test_main.cpp`, initial `.make/test.sh` compiling/running tests into `bin/fdrp2040-tests`, and `test` target; locked by `make test` compiling and running the runner.
- [ ] 002.4 Harness smoke case — add `fdrp2040/tests/test_harness_smoke.cpp` with Catch2 case `harness smoke`; locked by `make test` reporting the case passing.
- [ ] 002.5 Check script and target — add `.make/check.sh` portable syntax pass and `check` Make target; locked by `make check` exit 0 and failure on syntax errors.
- [ ] 002.6 Lint script and target — add `.make/lint.sh` cppcheck runner and `lint` Make target; locked by missing-tool skip and clean-tree exit 0.
- [ ] 002.7 Format script and target — add `.make/fmt.sh` clang-format runner and `fmt` Make target; locked by missing-tool skip and clean-tree exit 0.
- [ ] 002.8 Quality gate — add `.make/quality.sh` running fmt → lint → test → build and `quality` Make target; locked by `make quality` exit 0.
- [ ] 002.9 Local flash helper and run/flash targets — extend build output with executable `bin/fdrp2040` helper and add `.make/run.sh`/`.make/flash.sh`; locked by helper usage, `make run`, and `make flash` without mount.
- [ ] 002.10 Clean script and target — finalize `.make/clean.sh` to remove build, host objects, helper, UF2/ELF, and test binary while preserving `bin/.gitkeep`; locked by `make clean` path check.
