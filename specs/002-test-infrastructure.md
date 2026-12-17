# 002 — Test infrastructure

- Status: `specified`
- Depends on: `001`

## Goal

A contributor can run `make test` for host unit tests and `make quality` to gate a clean firmware build plus those tests without requiring attached RP2040 hardware.

## Invariants

From [000-constitution.md](000-constitution.md):

- `Makefile` / `.make/` are the contributor entry points.
- Host tests live under `tests/host/` and compile with desktop GCC/Clang (C11).
- Firmware remains heap-free; host tests may use the host libc freely.
- `make quality` is the aggregate gate used by later specs.
- Hardware libfido2 checks remain Acceptance on feature specs; they are not required for CI without silicon.

## Behavior

### Make targets

| Target | Behavior |
| --- | --- |
| `make build` | Configures and builds firmware (from `001`); exit 0 on success |
| `make test` | Builds and runs host unit tests via `.make/test.sh`; exit 0 iff all tests pass |
| `make quality` | Runs `.make/quality.sh`: at minimum `make test` then `make build`; exit 0 iff both succeed |
| `make flash` | Optional helper to copy/flash UF2 when `UF2_MOUNT` or device path is provided; may no-op with a clear message if no device |
| `make clean` | Removes firmware and host-test build artifacts |

### Host test layout

- `tests/host/` contains a small CMake or Make-based host binary (for example `tests/host/CMakeLists.txt` or `tests/host/Makefile`) producing `fdrp2040_host_tests`.
- Initial suite includes a smoke test that always passes (for example `test_harness_smoke`) so `make test` is green before feature specs add cases.
- Later specs add test translation units under `tests/host/` (e.g. `test_ctaphid_frame.c`, `test_cbor_getinfo.c`) linked into the same runner.
- Shared pure-logic sources needed by host tests may be compiled for the host from `src/` modules that have no Pico SDK dependency, or from `tests/host/stubs/` doubles. Firmware-only files must not be force-included on host without stubs.

### Quality script expectations

- `.make/quality.sh` fails fast on first failing step.
- Prints clear pass/fail summaries for test and build phases.
- Does not require `fido2-token` or USB hardware.

### Directory tree checkpoint (Milestone alignment)

After `001`+`002`, the tree includes at least:

```text
fdrp2040/
├── CMakeLists.txt
├── Makefile
├── .make/
│   ├── build.sh
│   ├── test.sh
│   └── quality.sh
├── LICENSE
├── README.md
├── README-PT.md
├── .gitignore
├── specs/
├── src/
│   ├── main.c
│   └── usb/
│       ├── tusb_config.h
│       ├── usb_descriptors.c
│       └── usb_descriptors.h
└── tests/
    └── host/
```

## Acceptance

- `make test` builds and runs the host runner; smoke test passes.
- `make quality` exits 0 on a clean tree after `001` artifacts exist.
- Named tests: at least `test_harness_smoke` (exact symbol may be `TestHarnessSmoke` or `test_harness_smoke` depending on the chosen minimal runner; document the chosen name in the test file and keep it stable).
- Human checkpoint: running `make quality` on a developer machine with Pico SDK installed completes without hardware attached.

## Out of scope

- CTAPHID protocol tests beyond harness placeholders (`003`).
- Flash/crypto host tests (`004`).
- CTAP2 CBOR tests (`005`, `006`).
- Documentation tree (`007`).

## Tasks

Check a box only in the change that implements that task. One change implements one task and stops. Set this spec to `done` in [INDEX.md](INDEX.md) only when every box is checked. Prefer one git commit per task.

- [ ] 002.1 Host test runner skeleton — add `tests/host/` build files producing `fdrp2040_host_tests`; locked by compiling the runner binary.
- [ ] 002.2 Smoke test — add `test_harness_smoke` and ensure the runner executes it; locked by running the host binary exit 0.
- [ ] 002.3 `make test` — wire `.make/test.sh` and Makefile `test` target to build and execute the host runner; locked by `make test` exit 0.
- [ ] 002.4 `make quality` — add `.make/quality.sh` running tests then firmware build; locked by `make quality` exit 0.
- [ ] 002.5 Flash helper — add `make flash` / `.make/flash.sh` that copies the UF2 when `UF2_MOUNT` is set or prints a clear message when absent; locked by `make flash` exit 0 without breaking `make quality`.
