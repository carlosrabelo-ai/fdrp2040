#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

BUILD_DIR="${BUILD_DIR:-build}"
BOARD="${PICO_BOARD:-pico}"

if [[ -z "${PICO_SDK_PATH:-}" ]]; then
	echo "error: PICO_SDK_PATH is not set" >&2
	echo "Set it to your Raspberry Pi Pico SDK installation, for example:" >&2
	echo "  export PICO_SDK_PATH=/path/to/pico-sdk" >&2
	exit 1
fi

if [[ ! -d "$PICO_SDK_PATH" ]]; then
	echo "error: PICO_SDK_PATH does not exist: $PICO_SDK_PATH" >&2
	exit 1
fi

if [[ ! -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ]]; then
	echo "error: PICO_SDK_PATH does not look like a Pico SDK tree: $PICO_SDK_PATH" >&2
	exit 1
fi

if [[ ! -f "$ROOT/CMakeLists.txt" ]]; then
	echo "error: CMakeLists.txt not found in $ROOT (firmware CMake target not added yet)" >&2
	exit 1
fi

mkdir -p "$BUILD_DIR"
cmake -S "$ROOT" -B "$BUILD_DIR" -DPICO_BOARD="$BOARD"
cmake --build "$BUILD_DIR" --parallel

UF2="$BUILD_DIR/fdrp2040.uf2"
ELF="$BUILD_DIR/fdrp2040.elf"
if [[ -f "$UF2" ]]; then
	mkdir -p bin
	cp -f "$UF2" bin/fdrp2040.uf2
	echo "Done: $UF2 (copied to bin/fdrp2040.uf2)"
fi
if [[ -f "$ELF" ]]; then
	mkdir -p bin
	cp -f "$ELF" bin/fdrp2040.elf
	echo "Done: $ELF (copied to bin/fdrp2040.elf)"
fi
