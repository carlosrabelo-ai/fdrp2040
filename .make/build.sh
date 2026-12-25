#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$REPO_ROOT/build}"
BIN_DIR="$REPO_ROOT/bin"
BINARY_NAME="${BINARY_NAME:-fdrp2040}"
BOARD="${PICO_BOARD:-pico}"
BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}"

cd "$REPO_ROOT"

source "$SCRIPT_DIR/pico_sdk.sh"
resolve_pico_sdk_path "$REPO_ROOT"

QCBOR_DIR="$REPO_ROOT/third_party/qcbor"
MICRO_ECC_DIR="$REPO_ROOT/third_party/micro-ecc"
if [[ ! -f "$QCBOR_DIR/src/qcbor_decode.c" || ! -f "$MICRO_ECC_DIR/uECC.c" ||
	! -f "$REPO_ROOT/pico_sdk_import.cmake" ]]; then
	echo "error: local third-party dependencies are missing" >&2
	echo "hint:  run make setup" >&2
	exit 1
fi

if [[ ! -f "$REPO_ROOT/CMakeLists.txt" ]]; then
	echo "error: CMakeLists.txt not found in $REPO_ROOT" >&2
	exit 1
fi

mkdir -p "$BUILD_DIR" "$BIN_DIR"
cmake -S "$REPO_ROOT" -B "$BUILD_DIR" \
	-DPICO_BOARD="$BOARD" \
	-DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
	-DPICO_SDK_PATH="$PICO_SDK_PATH"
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

# Host-side flash helper: finds the UF2 next to itself (repo bin/), or under
# ../share/<name>/ (installed prefix) or /usr/share/<package>/ (.deb).
HELPER="$BIN_DIR/$BINARY_NAME"
cat >"$HELPER" <<EOF
#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="\$(cd "\$(dirname "\$0")" && pwd)"
UF2=""

for candidate in "\$SCRIPT_DIR/${BINARY_NAME}.uf2" "\$SCRIPT_DIR/../share/${BINARY_NAME}/${BINARY_NAME}.uf2" "\$SCRIPT_DIR"/../share/*/"${BINARY_NAME}.uf2"; do
	if [[ -f "\$candidate" ]]; then
		UF2="\$candidate"
		break
	fi
done

if [[ -z "\$UF2" ]]; then
	echo "error: ${BINARY_NAME}.uf2 not found" >&2
	echo "hint:  run make build, install the .deb, or re-run make install" >&2
	exit 1
fi

echo "${BINARY_NAME} firmware flash helper"
echo "UF2: \$UF2"

if [[ \$# -ge 1 ]]; then
	DEST="\$1"
	if [[ ! -d "\$DEST" ]]; then
		echo "error: mount path is not a directory: \$DEST" >&2
		exit 1
	fi
	cp -f "\$UF2" "\$DEST/"
	echo "Copied to \$DEST/"
	exit 0
fi

echo "Usage: ${BINARY_NAME} [RPI-RP2-mount-path]"
echo "Example: ${BINARY_NAME} /media/\$USER/RPI-RP2"
EOF
chmod +x "$HELPER"
echo "Done: $HELPER"
