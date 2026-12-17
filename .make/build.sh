#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$REPO_ROOT/build}"
BIN_DIR="$REPO_ROOT/bin"
BINARY_NAME="${BINARY_NAME:-fdrp2040}"
BOARD="${PICO_BOARD:-pico}"

cd "$REPO_ROOT"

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

if [[ ! -f "$REPO_ROOT/CMakeLists.txt" ]]; then
	echo "error: CMakeLists.txt not found in $REPO_ROOT" >&2
	exit 1
fi

mkdir -p "$BUILD_DIR" "$BIN_DIR"
cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -DPICO_BOARD="$BOARD"
cmake --build "$BUILD_DIR" --parallel

UF2="$BUILD_DIR/${BINARY_NAME}.uf2"
ELF="$BUILD_DIR/${BINARY_NAME}.elf"
if [[ -f "$UF2" ]]; then
	cp -f "$UF2" "$BIN_DIR/${BINARY_NAME}.uf2"
	echo "Done: $UF2 (copied to bin/${BINARY_NAME}.uf2)"
fi
if [[ -f "$ELF" ]]; then
	cp -f "$ELF" "$BIN_DIR/${BINARY_NAME}.elf"
	echo "Done: $ELF (copied to bin/${BINARY_NAME}.elf)"
fi

# Host-side helper for install/package skeletons (flash instructions).
HELPER="$BIN_DIR/$BINARY_NAME"
cat >"$HELPER" <<EOF
#!/usr/bin/env bash
set -euo pipefail
ROOT="\$(cd "\$(dirname "\$0")" && pwd)"
UF2="\$ROOT/${BINARY_NAME}.uf2"
echo "fdrp2040 firmware flash helper"
echo "UF2: \$UF2"
if [[ ! -f "\$UF2" ]]; then
  echo "error: UF2 missing; run make build first" >&2
  exit 1
fi
if [[ \$# -ge 1 ]]; then
  DEST="\$1"
  cp -f "\$UF2" "\$DEST/"
  echo "Copied to \$DEST/"
  exit 0
fi
echo "Usage: $BINARY_NAME [RPI-RP2-mount-path]"
echo "Example: $BINARY_NAME /media/\$USER/RPI-RP2"
EOF
chmod +x "$HELPER"
echo "Done: $HELPER"
